// SPDX-FileCopyrightText: Copyright 2026 Alex Indigo
// SPDX-License-Identifier: GPL-3.0-or-later

// Test-only external-memory target: drives the actual profiles window. Only
// scrambled password input and non-secret event names cross the pipe.
#include "pageinuse.h"

#include "browserwindows.h"
#include "platform.h"

#include <QSocketNotifier>

#include <unistd.h>

#include <cstdio>

using namespace wakaba;
using namespace Qt::StringLiterals;

namespace {

void tell(const QJsonObject &message)
{
    const QByteArray bytes = QJsonDocument(message).toJson(QJsonDocument::Compact);
    std::printf("%s\n", bytes.constData());
    std::fflush(stdout);
}

Password passwordOf(const QJsonObject &command)
{
    const QByteArray scrambled =
            QByteArray::fromHex(command.value(u"password"_s).toString().toLatin1());
    QString text;
    text.reserve(scrambled.size() / 2);
    for (qsizetype i = 0; i + 1 < scrambled.size(); i += 2) {
        const auto unit = char16_t(quint8(scrambled[i]) << 8 | quint8(scrambled[i + 1]));
        text.append(QChar(char16_t(unit ^ 0x5a5a)));
    }
    return Password::take(text);
}

class Probe : public QObject
{
public:
    Probe(Engine &engine, const QString &directory) : m_windows(&engine, directory)
    {
        m_shown = m_windows.openInitial();
        m_window = m_shown ? m_shown->window() : nullptr;
        if (!m_window || !QTest::qWaitForWindowExposed(m_window))
            qFatal("The profile flow probe window could not open");
        connect(m_shown->controller(), &ProfilesController::created, this, [this](const QUuid &id) {
            m_profile = id;
            tell({{u"event"_s, u"created"_s}});
        });
        connect(m_windows.sessions(), &ProfileSessions::sessionChanged, this,
                [this](const QUuid &) { tellState(); });
        connect(m_windows.sessions(), &ProfileSessions::unlockRefused, this,
                [](const QUuid &) { tell({{u"event"_s, u"refused"_s}}); });
        connect(m_windows.closing(), &EntryClosing::windowClosed, this,
                [] { tell({{u"event"_s, u"window closed"_s}}); });
        connect(m_windows.forgetting(), &Forgetting::forgotten, this,
                [] { tell({{u"event"_s, u"forgotten"_s}}); });
        connect(&m_windows, &BrowserWindows::allClosed, this, [] { QCoreApplication::exit(); });
    }

    void stop() { m_windows.quit(); }

    bool run(const QJsonObject &command)
    {
        const QString action = command.value(u"do"_s).toString();
        if (action == u"stop")
            return false;
        if (action == u"create") {
            Password secret = passwordOf(command);
            const auto inputs = prepareProfileForm(m_window, command.value(u"name"_s).toString());
            if (inputs.size() != 2)
                qFatal("The profile creation inputs are missing");
            typeSecret(inputs.first(), secret);
            typeSecret(inputs.last(), secret);
            secret.wipe();
            QTest::keyClick(m_window, Qt::Key_Return);
        } else if (action == u"lock") {
            m_windows.closing()->lockAll();
        } else if (action == u"another window") {
            m_windows.openAs(*m_shown);
            tell({{u"event"_s, u"windows"_s}, {u"open"_s, openIn()}});
        } else if (action == u"close profile") {
            m_shown->entries()->select(EntryKind::Profile, m_profile);
            m_windows.closing()->closeEntry(m_shown->entries()->selectedEntry());
        } else if (action == u"guest") {
            m_shown->entries()->selectGuest();
            tell({{u"event"_s, u"guest"_s}});
        } else if (action == u"close guest") {
            m_windows.closing()->closeEntry(m_shown->entries()->selectedEntry());
        } else if (action == u"use page") {
            usePageBehind(QUrl(command.value(u"address"_s).toString()));
        } else if (action == u"choose") {
            m_shown->entries()->select(EntryKind::Profile, m_profile);
            tell({{u"event"_s, u"windows"_s}, {u"open"_s, openIn()}});
        } else if (action == u"close window") {
            // The commands are for the other one from here on.
            BrowserWindow *closing = m_shown;
            m_shown = m_windows.windows().last();
            m_window = m_shown->window();
            closing->window()->close();
        } else if (action == u"windows") {
            tell({{u"event"_s, u"windows"_s}, {u"open"_s, openIn()}});
        } else if (action == u"unlock") {
            Password secret = passwordOf(command);
            const auto inputs = passwordInputs(m_window);
            if (inputs.size() != 1)
                qFatal("The profile unlock input is missing");
            typeSecret(inputs.first(), secret);
            secret.wipe();
            QTest::keyClick(m_window, Qt::Key_Return);
        } else if (action == u"keep password") {
            m_kept = passwordOf(command);
            tell({{u"event"_s, u"kept"_s}});
        } else {
            qFatal("The profile flow probe received an unknown command");
        }
        return true;
    }

private:
    // The page at this address has a link to the one that is meant, so nobody says here what
    // is searched for later.
    void usePageBehind(const QUrl &address)
    {
        const PageView *view = nullptr;
        QString problem = u"opening"_s;
        const auto isThere = [&](bool behind) {
            return waitFor([&] {
                view = Program::pageOf(m_shown);
                return view && !view->title().isEmpty() && !view->isLoading()
                        && (view->title() == u"Way in") != behind;
            });
        };
        if (waitFor([&] { return Program::pageOf(m_shown); }))
            Program::pageOf(m_shown)->open(address);
        if (isThere(false)) {
            wakaba::run(view, u"location = document.querySelector('a').href"_s);
            problem = isThere(true) ? usePage(m_shown) : u"following"_s;
        }
        tell({{u"event"_s, u"used"_s}, {u"problem"_s, problem}});
    }

    // In how many windows the profile is open.
    int openIn() { return int(m_windows.entries()->ofProfile(m_profile).size()); }

    void tellState()
    {
        const auto *session = m_windows.sessions()->session(m_profile);
        if (!session)
            return;
        if (session->state() == ProfileSession::State::Locked)
            tell({{u"event"_s, u"locked"_s}});
        else if (session->state() == ProfileSession::State::Unlocked)
            tell({{u"event"_s, u"unlocked"_s}});
    }

    BrowserWindows m_windows;
    BrowserWindow *m_shown = nullptr;
    QQuickWindow *m_window = nullptr;
    QUuid m_profile;
    Password m_kept;
};

void stopProbe(QSocketNotifier &commands, Probe *probe)
{
    commands.setEnabled(false);
    if (probe)
        probe->stop();
    else
        QCoreApplication::exit();
}

} // namespace

int main(int argc, char **argv)
{
    if (const auto code = Engine::runHelperProcess(argc, argv))
        return *code;
    platform::prepareProcess();
    qputenv("QT_QUICK_BACKEND", "software");
    QGuiApplication app(argc, argv);
    QGuiApplication::setQuitOnLastWindowClosed(false);
    Engine engine;
    std::unique_ptr<Probe> probe;
    QObject::connect(&engine, &Engine::initialized, [&] {
        probe = std::make_unique<Probe>(engine, QCoreApplication::arguments().value(1));
        tell({{u"event"_s, u"ready"_s}, {u"pid"_s, getpid()}});
    });
    if (!engine.start(argc, argv))
        return 1;
    QByteArray input;
    QSocketNotifier commands(STDIN_FILENO, QSocketNotifier::Read);
    QObject::connect(&commands, &QSocketNotifier::activated, [&] {
        char buffer[4096];
        const ssize_t count = read(STDIN_FILENO, buffer, sizeof(buffer));
        if (count <= 0) {
            stopProbe(commands, probe.get());
            return;
        }
        input.append(buffer, count);
        for (qsizetype end = input.indexOf('\n'); end >= 0; end = input.indexOf('\n')) {
            const QByteArray line = input.first(end);
            input.remove(0, end + 1);
            if (!probe || !probe->run(QJsonDocument::fromJson(line).object())) {
                stopProbe(commands, probe.get());
                return;
            }
        }
    });
    QGuiApplication::exec();
    probe.reset();
    engine.stop();
    tell({{u"event"_s, u"stopped"_s}});
    return 0;
}
