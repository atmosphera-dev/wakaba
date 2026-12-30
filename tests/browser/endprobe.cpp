// SPDX-FileCopyrightText: Copyright 2026 Alex Indigo
// SPDX-License-Identifier: GPL-3.0-or-later

// The program with a password profile that opens by itself, for test_sessionend.py:
// endprobe <folder of the profiles> <address>. Prints "saved" whenever Alloy has written the
// cookies, and "ended" at the very end.

#include "alloyprofilebackend.h"
#include "browserwindows.h"
#include "encryptedprofile.h"
#include "engine.h"
#include "pageview.h"
#include "platform.h"
#include "profilesessions.h"
#include "untiltheend.h"

#include <QGuiApplication>
#include <QQuickWindow>
#include <QTimer>

#include <cstdio>

using namespace wakaba;

namespace {

void say(const char *what)
{
    std::printf("%s\n", what);
    std::fflush(stdout);
}

AlloyCalls calls()
{
    AlloyCalls calls = AlloyCalls::real();
    calls.flushCookies = [flush = calls.flushCookies](auto context, std::function<void()> done) {
        return flush(context, [done] {
            say("saved");
            done();
        });
    };
    return calls;
}

} // namespace

int main(int argc, char **argv)
{
    if (const auto exitCode = Engine::runHelperProcess(argc, argv))
        return *exitCode;
    platform::prepareProcess();
    QGuiApplication app(argc, argv);
    Engine engine(std::make_unique<AlloyProfileBackend>(calls(), ProfileTimes()));
    if (!engine.start(argc, argv))
        return 1;

    auto windows = std::make_unique<BrowserWindows>(&engine, app.arguments().at(1));
    ProfileSessions &sessions = *windows->sessions();
    QString text = QStringLiteral("the end of the session");
    const auto known = sessions.registry().profiles();
    BrowserWindow *opened = known.isEmpty() ? windows->open() : windows->openInitial();
    if (known.isEmpty()) {
        QObject::connect(&sessions, &ProfileSessions::createFinished, opened,
                         [opened](ProfileSessions::CreateResult, const QUuid &id) {
                             opened->entries()->select(EntryKind::Profile, id);
                         });
        windows->holders()->expectNew(opened->entries()->window());
        sessions.create(QStringLiteral("Lava"), {}, Password::take(text));
    } else {
        sessions.session(known.first().id)->unlock(Password::take(text));
        windows->holders()->expect(opened->entries()->window(), known.first().id);
    }
    const QPointer<BrowserWindow> window = opened;
    QTimer untilOpen;
    QObject::connect(&untilOpen, &QTimer::timeout, [&] {
        if (!window || !window->entries()->usedContext())
            return;
        auto *view = window->window()->property("view").value<PageView *>();
        untilOpen.stop();
        view->open(QUrl(app.arguments().at(2)));
    });
    untilOpen.start(50);
    const int exitCode = runUntilTheEnd(engine, std::move(windows));
    say("ended");
    return exitCode;
}
