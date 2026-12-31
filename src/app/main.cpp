// SPDX-FileCopyrightText: Copyright 2026 Alex Indigo
// SPDX-License-Identifier: GPL-3.0-or-later

#include "browserwindows.h"
#include "engine.h"
#include "onlyprogram.h"
#include "platform.h"
#include "startaddress.h"
#include "untiltheend.h"

#include <QEventLoop>
#include <QGuiApplication>

#include <chrono>
#include <cstdio>

using namespace wakaba;
using namespace std::chrono_literals;

namespace {

// A slow computer needs a while to start the other one.
constexpr auto handingOverPatience = 10s;

// Returns false when there is nobody any more to take it, and this program is the one.
bool handOver(OnlyProgram &program, const StartRequest &request)
{
    bool taken = false;
    QEventLoop waiting;
    HandingOver handing(program, request, handingOverPatience);
    QObject::connect(&handing, &HandingOver::taken, &waiting, [&] {
        taken = true;
        waiting.quit();
    });
    QObject::connect(&handing, &HandingOver::ownTurn, &waiting, &QEventLoop::quit);
    QObject::connect(&handing, &HandingOver::unanswered, &waiting,
                     [] { std::fputs("Wakaba is running, but doesn't answer yet.\n", stderr); });
    // Not before the loop runs: it can be over at once.
    QMetaObject::invokeMethod(&handing, &HandingOver::start, Qt::QueuedConnection);
    waiting.exec();
    return taken;
}

} // namespace

int main(int argc, char **argv)
{
    if (const auto exitCode = Engine::runHelperProcess(argc, argv))
        return *exitCode;

    // Wakaba leaves nothing on disk that the user didn't ask for.
    platform::prepareProcess();
    QCoreApplication::setAttribute(Qt::AA_DisableShaderDiskCache);

    QGuiApplication app(argc, argv);
    QCoreApplication::setApplicationName(QStringLiteral("wakaba"));
    QGuiApplication::setApplicationDisplayName(QStringLiteral("Wakaba"));

    const QStringList arguments = QCoreApplication::arguments().sliced(1);
    const auto address = startAddress(arguments);
    if (!address) {
        std::fputs("Usage: wakaba [address of a web page]\n", stderr);
        return 2;
    }

    // Before the engine, which takes its time.
    OnlyProgram program(platform::runtimeFolder(),
                        platform::desktopName(QProcessEnvironment::systemEnvironment(),
                                              QGuiApplication::platformName()));
    const StartRequest request{arguments.value(0), qgetenv("XDG_ACTIVATION_TOKEN")};
    if (!program.claim() && handOver(program, request))
        return 0;

    Engine engine;
    if (!engine.start(argc, argv)) {
        std::fputs("Wakaba can't start: the Alloy engine didn't start.\n", stderr);
        return 1;
    }

    auto windows = std::make_unique<BrowserWindows>(&engine);
    if (!windows->openInitial(address->first, address->otherwise))
        return 1;
    program.serve([opened = windows.get()](const StartRequest &wanted) {
        // Never trust what comes from outside of the process.
        const auto place = startAddress(wanted.text.isEmpty() ? QStringList()
                                                              : QStringList(wanted.text));
        if (place && !place->first.isEmpty())
            opened->open(EntryKind::NoProfile, {}, place->first, place->otherwise);
        else if (place)
            opened->openAnother();
        return true;
    });
    // From here on nobody opens anything any more.
    QObject::connect(&app, &QCoreApplication::aboutToQuit, &program, &OnlyProgram::leave);
    return runUntilTheEnd(engine, std::move(windows));
}
