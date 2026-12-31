// SPDX-FileCopyrightText: Copyright 2026 Alex Indigo
// SPDX-License-Identifier: GPL-3.0-or-later

// Test-only target for a search from outside: a Wakaba that takes links over the session bus as
// the program does. Their addresses never come through the pipe.
#include "programfortests.h"

#include "busservice.h"
#include "idtext.h"
#include "onlyprogram.h"
#include "placelist.h"
#include "platform.h"
#include "profilesettingseditor.h"
#include "startaddress.h"

#include <QSocketNotifier>

#include <unistd.h>

#include <cstdio>

using namespace wakaba;
using namespace Qt::StringLiterals;

namespace {

void tell(const QString &event, QJsonObject more = {})
{
    more.insert(u"event"_s, event);
    std::printf("%s\n", QJsonDocument(more).toJson(QJsonDocument::Compact).constData());
    std::fflush(stdout);
}

class Probe : public QObject
{
public:
    Probe(Engine &engine, const QString &directory)
        : m_windows(&engine, directory),
          m_program(platform::runtimeFolder(), u"bus-probe"_s),
          m_places(m_windows.sessions()->registry(), *m_windows.computer()),
          m_service(
                  m_places,
                  [this](const StartRequest &wanted, const BusService::Answered &answered) {
                      m_program.ask(wanted, answered);
                  },
                  BusService::Role::Browser)
    {
        if (!m_program.claim())
            qFatal("There is another bus probe");
        m_program.serve([this](const StartRequest &wanted) {
            return m_windows.openFromOutside(startAddressOf(wanted), wanted.activation);
        });
        connect(&m_windows, &BrowserWindows::settled, &m_program, &OnlyProgram::goOn);
        connect(m_windows.sessions(), &ProfileSessions::sessionChanged, this,
                [this](const QUuid &id) {
                    const ProfileSession *session = m_windows.sessions()->session(id);
                    if (session && session->state() == ProfileSession::State::Locked)
                        tell(u"locked"_s, {{u"id"_s, idToText(id)}});
                });
        connect(m_windows.forgetting(), &Forgetting::forgotten, this, [] { tell(u"forgotten"_s); });
        connect(&m_windows, &BrowserWindows::allClosed, this, [] { QCoreApplication::exit(); });
        m_window = m_windows.open();
        if (!Program::isShown(m_window))
            qFatal("The window of the bus probe could not open");
    }

    void stop() { m_windows.quit(); }

    // Each command is answered with "done", and whether it was possible.
    bool run(const QJsonObject &command)
    {
        const QString action = command.value(u"do"_s).toString();
        if (action == u"stop")
            return false;
        tell(u"done"_s, {{u"what"_s, action}, {u"ok"_s, isDone(action, command)}});
        return true;
    }

private:
    bool isDone(const QString &action, const QJsonObject &command)
    {
        const QString name = command.value(u"name"_s).toString();
        if (action == u"create") {
            QString text = Program::password;
            return m_windows.sessions()->create(name, {}, Password::take(text))
                    == ProfileSessions::CreateResult::Created;
        }
        // As the kid does it, in the bar.
        if (action == u"choose")
            return Program::choose(m_window, name);
        if (action == u"unlock")
            return Program::unlock(m_window);
        if (action == u"close")
            return Program::press(m_window, u"Close %1"_s.arg(name));
        if (action == u"allow") {
            ProfileSettingsEditor *settings =
                    m_windows.holders()->settingsOf(idToText(m_window->entries()->profile()));
            return settings && settings->addSite(command.value(u"site"_s).toString(), true);
        }
        const auto page = [this] { return Program::pageOf(m_window); };
        if (action == u"wait for the page")
            return waitFor([&] {
                return page() && page()->title() == name && !page()->isLoading()
                        && !page()->isOwnPage();
            });
        if (action == u"wait for the refusal")
            return waitFor([&] { return page() && page()->isOwnPage() && !page()->isLoading(); });
        if (action == u"wait for the lock page")
            return waitFor([this] { return passwordInputs(m_window->window()).size() == 1; });
        qFatal("The bus probe received an unknown command");
    }

    BrowserWindows m_windows;
    OnlyProgram m_program;
    const PlaceList m_places;
    BusService m_service;
    BrowserWindow *m_window = nullptr;
};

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
        tell(u"ready"_s, {{u"pid"_s, getpid()}});
    });
    if (!engine.start(argc, argv))
        return 1;
    QByteArray input;
    QSocketNotifier commands(STDIN_FILENO, QSocketNotifier::Read);
    const auto stop = [&] {
        commands.setEnabled(false);
        if (probe)
            probe->stop();
        else
            QCoreApplication::exit();
    };
    QObject::connect(&commands, &QSocketNotifier::activated, [&] {
        char buffer[4096];
        const ssize_t count = read(STDIN_FILENO, buffer, sizeof(buffer));
        if (count <= 0) {
            stop();
            return;
        }
        input.append(buffer, count);
        for (qsizetype end = input.indexOf('\n'); end >= 0; end = input.indexOf('\n')) {
            const QByteArray line = input.first(end);
            input.remove(0, end + 1);
            if (!probe || !probe->run(QJsonDocument::fromJson(line).object())) {
                stop();
                return;
            }
        }
    });
    QGuiApplication::exec();
    probe.reset();
    engine.stop();
    tell(u"stopped"_s);
    return 0;
}
