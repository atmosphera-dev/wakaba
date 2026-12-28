// SPDX-FileCopyrightText: Copyright 2026 Alex Indigo
// SPDX-License-Identifier: GPL-3.0-or-later

// The window of the program, with any kind of context, for test_lists.py. Every line on
// standard input is a JSON object with a command in "do"; answers are written the same way.

#include "alloyprofilebackend.h"
#include "contexts_p.h"
#include "openpages.h"
#include "windowfortests.h"

#include "include/alloy/alloy_request_context.h"

#include <QSocketNotifier>

#include <unistd.h>

#include <cstdio>

using namespace wakaba;

namespace {

void tell(const QJsonObject &what)
{
    std::printf("%s\n", QJsonDocument(what).toJson(QJsonDocument::Compact).constData());
    std::fflush(stdout);
}

class Probe : public QObject
{
    Q_OBJECT

public:
    Probe(Engine &engine, const QString &profile) : m_engine(engine), m_profile(profile) { }

    ~Probe() override
    {
        close();
        if (!m_guestPages.isEmpty()) {
            QEventLoop closing;
            connect(&m_guestPages, &OpenPages::allClosed, &closing, &QEventLoop::quit);
            closing.exec();
        }
        delete m_guest;
    }

    // Returns false when it is time to go.
    bool run(const QJsonObject &command)
    {
        const QString what = command["do"_L1].toString();
        if (what == "stop"_L1)
            return false;
        if (what == "create profile"_L1) {
            QString password = u"correct horse battery"_s;
            m_engine.profiles()->create(m_profile, Password::take(password), [](bool ok) {
                tell({{"event"_L1, "created"_L1}, {"ok"_L1, ok}});
            });
        } else if (what == "open"_L1) {
            open(command["mode"_L1].toString(), QUrl(command["url"_L1].toString()));
        } else if (what == "go on"_L1) {
            view()->open(QUrl(command["url"_L1].toString()));
        } else if (what == "click"_L1) {
            const QPoint place =
                    view()->mapToScene(QPointF(command["x"_L1].toInt(), command["y"_L1].toInt()))
                            .toPoint();
            QTest::mouseMove(m_window, place);
            QTest::mouseClick(m_window, Qt::LeftButton, {}, place);
        } else if (what == "source"_L1) {
            auto *live = m_window->property("livePage").value<LivePage *>();
            const auto *source = live ? qobject_cast<SourceModel *>(live->sourceModel()) : nullptr;
            tell({{"event"_L1, "source"_L1},
                  {"text"_L1, source ? sourceText(source->rows()) : QString()}});
        } else if (what == "notice"_L1) {
            const auto *notice = m_window->findChild<QQuickItem *>(u"unprotectedNotice"_s);
            tell({{"event"_L1, "notice"_L1},
                  {"text"_L1,
                   notice && notice->isVisible() ? notice->property("text").toString()
                                                 : QString()}});
        } else if (what == "link rules"_L1) {
            const auto *context = m_window->property("context").value<BrowsingContext *>();
            const auto lists =
                    context->isReady() ? AlloyGetDataReadiness(context->native().context) : nullptr;
            const auto rules = lists ? lists->Get(ALLOY_DATA_PROVIDER_LOCAL_DATA_FILES) : nullptr;
            tell({{"event"_L1, "link rules"_L1},
                  {"ready"_L1, rules && rules->GetState() == ALLOY_DATA_READY}});
        } else if (what == "picture"_L1) {
            const bool ok = m_window->grabWindow().save(command["file"_L1].toString());
            tell({{"event"_L1, "picture"_L1}, {"ok"_L1, ok}});
        } else {
            tell({{"event"_L1, "unknown command"_L1}, {"do"_L1, what}});
        }
        return true;
    }

private:
    BrowsingContext *context(const QString &mode)
    {
        if (mode == "profile"_L1)
            return m_engine.profiles()->context(QUuid(QFileInfo(m_profile).fileName()));
        if (mode == "no profile"_L1)
            return m_engine.createNoProfileContext();
        // Wakaba has no guest windows yet, so this is made here.
        if (!m_guest) {
            auto native = std::make_unique<BrowsingContext::Native>();
            native->context = AlloyCreateMemoryRequestContext(nullptr);
            native->pages = &m_guestPages;
            m_guest = new BrowsingContext(std::move(native), nullptr);
        }
        return m_guest;
    }

    void open(const QString &mode, const QUrl &address)
    {
        close();
        m_qml = std::make_unique<QQmlApplicationEngine>();
        m_qml->setInitialProperties({
                {u"context"_s, QVariant::fromValue(context(mode))},
                {u"address"_s, address},
        });
        m_qml->loadFromModule("Wakaba", "BrowserWindow");
        if (m_qml->rootObjects().isEmpty())
            qFatal("The window can't be loaded");
        m_window = qobject_cast<QQuickWindow *>(m_qml->rootObjects().front());
    }

    void close()
    {
        m_window = nullptr;
        m_qml.reset();
    }

    PageView *view() const { return m_window->property("view").value<PageView *>(); }

    Engine &m_engine;
    const QString m_profile;
    OpenPages m_guestPages;
    BrowsingContext *m_guest = nullptr;
    std::unique_ptr<QQmlApplicationEngine> m_qml;
    QQuickWindow *m_window = nullptr;
};

} // namespace

// listsprobe <folder of the profile, named by its id>
int main(int argc, char **argv)
{
    if (const auto exitCode = Engine::runHelperProcess(argc, argv))
        return *exitCode;
    platform::prepareProcess();
    QGuiApplication app(argc, argv);
    QGuiApplication::setQuitOnLastWindowClosed(false);

    Engine engine;
    {
        Probe probe(engine, QCoreApplication::arguments().value(1));
        QObject::connect(&engine, &Engine::initialized,
                         [] { tell({{"event"_L1, "ready"_L1}, {"pid"_L1, getpid()}}); });
        if (!engine.start(argc, argv))
            return 1;

        QByteArray input;
        QSocketNotifier commands(STDIN_FILENO, QSocketNotifier::Read);
        QObject::connect(&commands, &QSocketNotifier::activated, [&] {
            char buffer[4096];
            const ssize_t count = read(STDIN_FILENO, buffer, sizeof(buffer));
            if (count <= 0) {
                QCoreApplication::exit();
                return;
            }
            input.append(buffer, count);
            for (qsizetype end = input.indexOf('\n'); end >= 0; end = input.indexOf('\n')) {
                const QByteArray line = input.first(end);
                input.remove(0, end + 1);
                if (!probe.run(QJsonDocument::fromJson(line).object())) {
                    commands.setEnabled(false);
                    // Not quit(), which would ask the window, and that asks the page.
                    QCoreApplication::exit();
                    return;
                }
            }
        });
        QGuiApplication::exec();
    }
    engine.stop();
    tell({{"event"_L1, "stopped"_L1}});
    return 0;
}

#include "listsprobe.moc"
