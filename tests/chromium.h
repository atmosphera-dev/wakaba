// SPDX-FileCopyrightText: Copyright 2026 Alex Indigo
// SPDX-License-Identifier: GPL-3.0-or-later

#pragma once

#include "protocoltransport.h"

#include <QDateTime>
#include <QElapsedTimer>
#include <QEventLoop>
#include <QHash>
#include <QJsonDocument>
#include <QJsonObject>
#include <QProcess>
#include <QSocketNotifier>
#include <QTemporaryDir>
#include <QTest>
#include <QTimer>

#include <fcntl.h>
#include <sys/resource.h>
#include <unistd.h>

#include <cerrno>
#include <chrono>
#include <functional>
#include <memory>

// A headless Chromium with one page, driven through a pipe: no port is opened.
//
// The page has two protocol sessions. One is the transport for the code under test, the
// other lets the test act as mouse and as the page's own scripts.
class Chromium : public QObject
{
    Q_OBJECT

public:
    class PageTransport : public wakaba::ProtocolTransport
    {
    public:
        explicit PageTransport(Chromium *chromium) : m_chromium(chromium) { }
        void send(const QByteArray &json) override
        {
            QJsonObject message = QJsonDocument::fromJson(json).object();
            sent.append(message);
            message.insert(QStringLiteral("sessionId"), m_chromium->m_codeSession);
            m_chromium->write(message);
        }
        void deliver(QJsonObject message)
        {
            message.remove(QStringLiteral("sessionId"));
            received.append(message);
            receive(QJsonDocument(message).toJson(QJsonDocument::Compact));
        }

        QList<QJsonObject> sent;
        QList<QJsonObject> received;

    private:
        Chromium *m_chromium;
    };

    explicit Chromium(const QString &program)
    {
        int toChild[2];
        int fromChild[2];
        if (::pipe2(toChild, O_CLOEXEC) != 0 || ::pipe2(fromChild, O_CLOEXEC) != 0)
            qFatal("no pipe");
        m_write = toChild[1];
        m_read = fromChild[0];
        m_process.setChildProcessModifier(
                [this, in = toChild[0], out = fromChild[1]] { prepareChild(in, out); });
        m_process.setStandardErrorFile(QProcess::nullDevice());
        m_process.setStandardOutputFile(QProcess::nullDevice());
        m_process.start(program,
                        {QStringLiteral("--remote-debugging-pipe"),
                         QStringLiteral("--window-size=800,600"), QStringLiteral("--no-first-run"),
                         QStringLiteral("--allow-file-access-from-files"),
                         QStringLiteral("--user-data-dir=") + m_profile.path()});
        m_process.waitForStarted();
        ::close(toChild[0]);
        ::close(fromChild[1]);

        m_notifier = std::make_unique<QSocketNotifier>(m_read, QSocketNotifier::Read);
        connect(m_notifier.get(), &QSocketNotifier::activated, this, &Chromium::read);

        const QJsonObject target = call(QStringLiteral("Target.createTarget"),
                                        {{QStringLiteral("url"), QStringLiteral("about:blank")},
                                         {QStringLiteral("width"), 800},
                                         {QStringLiteral("height"), 600}},
                                        {});
        const QJsonObject attach{{QStringLiteral("targetId"), target.value("targetId")},
                                 {QStringLiteral("flatten"), true}};
        const auto session = [&] {
            return call(QStringLiteral("Target.attachToTarget"), attach, {})
                    .value("sessionId")
                    .toString();
        };
        m_codeSession = session();
        m_testSession = session();
        call(QStringLiteral("Page.enable"));
    }

    ~Chromium() override
    {
        m_notifier.reset();
        ::close(m_write);
        ::close(m_read);
        if (!m_process.waitForFinished(5000)) {
            m_process.kill();
            m_process.waitForFinished();
        }
    }

    bool isUsable() const { return !m_testSession.isEmpty(); }

    // Asks as the test and waits for the answer.
    QJsonObject call(const QString &method, const QJsonObject &params = {})
    {
        return call(method, params, m_testSession);
    }

    void open(const QString &url)
    {
        m_loaded = false;
        const QJsonObject result =
                call(QStringLiteral("Page.navigate"), {{QStringLiteral("url"), url}});
        QVERIFY2(!result.contains("errorText"), qPrintable(result.value("errorText").toString()));
        waitForLoad();
    }
    void expectLoad() { m_loaded = false; }
    void waitForLoad() { QTRY_VERIFY_WITH_TIMEOUT(m_loaded, 20000); }

    // Runs in the page's own world, as the page's scripts do.
    QJsonValue run(const QString &script)
    {
        const QJsonObject reply = call(QStringLiteral("Runtime.evaluate"),
                                       {{QStringLiteral("expression"), script},
                                        {QStringLiteral("awaitPromise"), true},
                                        {QStringLiteral("returnByValue"), true}});
        if (reply.contains("exceptionDetails"))
            qWarning() << "page script failed:" << reply.value("exceptionDetails");
        return reply.value("result").toObject().value("value");
    }

    // Without waiting: a crashed page gives no answer.
    void crash()
    {
        write({{QStringLiteral("id"), ++m_lastId},
               {QStringLiteral("method"), QStringLiteral("Page.crash")},
               {QStringLiteral("sessionId"), m_testSession}});
    }

    void moveMouse(double x, double y)
    {
        call(QStringLiteral("Input.dispatchMouseEvent"),
             {{QStringLiteral("type"), QStringLiteral("mouseMoved")},
              {QStringLiteral("x"), x},
              {QStringLiteral("y"), y}});
    }
    // A movement that was made earlier and only arrives now.
    void moveMouse(double x, double y, std::chrono::seconds ago)
    {
        moveMouseAt(x, y, QDateTime::currentMSecsSinceEpoch() / 1000.0 - double(ago.count()));
    }
    // In seconds since 1970.
    void moveMouseAt(double x, double y, double when)
    {
        call(QStringLiteral("Input.dispatchMouseEvent"),
             {{QStringLiteral("type"), QStringLiteral("mouseMoved")},
              {QStringLiteral("x"), x},
              {QStringLiteral("y"), y},
              {QStringLiteral("timestamp"), when}});
    }
    void askForMenu(double x, double y)
    {
        for (const char *type : {"mousePressed", "mouseReleased"}) {
            call(QStringLiteral("Input.dispatchMouseEvent"),
                 {{QStringLiteral("type"), QLatin1StringView(type)},
                  {QStringLiteral("x"), x},
                  {QStringLiteral("y"), y},
                  {QStringLiteral("button"), QStringLiteral("right")},
                  {QStringLiteral("clickCount"), 1}});
        }
    }

    PageTransport transport{this};

private:
    void prepareChild(int input, int output)
    {
        // Page.crash is deliberate. Dumping the renderer can fill the test disk and
        // keeps it alive until the dump finishes, delaying the crash notification.
        const rlimit limit{0, 0};
        if (::setrlimit(RLIMIT_CORE, &limit) != 0)
            m_process.failChildProcessModifier("setrlimit(RLIMIT_CORE)", errno);
        // Chromium reads from 3 and writes to 4. The copies come first, as the pipes may
        // themselves sit on these numbers.
        const int inCopy = ::fcntl(input, F_DUPFD, 10);
        const int outCopy = ::fcntl(output, F_DUPFD, 10);
        ::dup2(inCopy, 3);
        ::dup2(outCopy, 4);
        ::close(inCopy);
        ::close(outCopy);
    }

    QJsonObject call(const QString &method, const QJsonObject &params, const QString &session)
    {
        const int id = ++m_lastId;
        QJsonObject message{{QStringLiteral("id"), id},
                            {QStringLiteral("method"), method},
                            {QStringLiteral("params"), params}};
        if (!session.isEmpty())
            message.insert(QStringLiteral("sessionId"), session);

        QEventLoop loop;
        QJsonObject result;
        m_waiting.insert(id, [&](const QJsonObject &reply) {
            if (reply.contains("error"))
                qWarning() << method << reply.value("error");
            result = reply.value("result").toObject();
            loop.quit();
        });
        QTimer::singleShot(20000, &loop, &QEventLoop::quit);
        write(message);
        loop.exec();
        m_waiting.remove(id);
        return result;
    }

    void write(const QJsonObject &message)
    {
        const QByteArray bytes = QJsonDocument(message).toJson(QJsonDocument::Compact) + '\0';
        for (qsizetype done = 0; done < bytes.size();) {
            const ssize_t count = ::write(m_write, bytes.constData() + done, bytes.size() - done);
            if (count <= 0)
                return;
            done += count;
        }
    }

    void read()
    {
        QByteArray chunk(1 << 16, Qt::Uninitialized);
        const ssize_t count = ::read(m_read, chunk.data(), chunk.size());
        if (count <= 0) {
            m_notifier->setEnabled(false);
            return;
        }
        m_buffer.append(chunk.constData(), count);
        for (qsizetype end; (end = m_buffer.indexOf('\0')) >= 0;) {
            const QJsonObject message = QJsonDocument::fromJson(m_buffer.first(end)).object();
            m_buffer.remove(0, end + 1);
            receive(message);
        }
    }

    void receive(const QJsonObject &message)
    {
        const QString session = message.value("sessionId").toString();
        if (!session.isEmpty() && session == m_codeSession) {
            transport.deliver(message);
        } else if (message.contains("id")) {
            if (const auto done = m_waiting.value(message.value("id").toInt()))
                done(message);
        } else if (message.value("method") == QLatin1StringView("Page.loadEventFired")) {
            m_loaded = true;
        }
    }

    QTemporaryDir m_profile;
    QProcess m_process;
    int m_write = -1;
    int m_read = -1;
    std::unique_ptr<QSocketNotifier> m_notifier;
    QByteArray m_buffer;
    QString m_codeSession;
    QString m_testSession;
    QHash<int, std::function<void(const QJsonObject &)>> m_waiting;
    int m_lastId = 1'000'000;
    bool m_loaded = false;
};
