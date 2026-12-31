// SPDX-FileCopyrightText: Copyright 2026 Alex Indigo
// SPDX-License-Identifier: GPL-3.0-or-later

#include "browserwindows.h"
#include "engine.h"
#include "onlyprogram.h"
#include "platform.h"
#include "problemwindow.h"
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

enum class Outcome {
    // The Wakaba that runs already does it.
    Taken,
    // There is no other one any more, and this one has its place.
    OwnTurn,
    // The kid doesn't want to wait for the other one.
    GivenUp,
};

Outcome handOver(OnlyProgram &program, const StartRequest &request)
{
    Outcome outcome = Outcome::GivenUp;
    QEventLoop waiting;
    const auto end = [&](Outcome with) {
        outcome = with;
        waiting.quit();
    };
    std::unique_ptr<ProblemWindow> silence;
    HandingOver handing(program, request, handingOverPatience);
    QObject::connect(&handing, &HandingOver::taken, &waiting, [&] { end(Outcome::Taken); });
    QObject::connect(&handing, &HandingOver::ownTurn, &waiting, [&] { end(Outcome::OwnTurn); });
    QObject::connect(&handing, &HandingOver::unanswered, &waiting, [&] {
        if (silence)
            return;
        std::fputs("Wakaba is running, but doesn't answer.\n", stderr);
        silence = std::make_unique<ProblemWindow>(ProblemWindow::Problem::NoAnswer);
        QObject::connect(silence.get(), &ProblemWindow::dismissed, &waiting,
                         [&] { end(Outcome::GivenUp); });
    });
    // Not before the loop runs: it can be over at once.
    QMetaObject::invokeMethod(&handing, &HandingOver::start, Qt::QueuedConnection);
    waiting.exec();
    return outcome;
}

// Until the kid has read it.
int sayThatItCannotStart()
{
    const ProblemWindow problem(ProblemWindow::Problem::CannotStart);
    if (problem.window()) {
        QObject::connect(&problem, &ProblemWindow::dismissed, qApp,
                         [] { QCoreApplication::exit(); });
        QGuiApplication::exec();
    }
    return 1;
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
    QGuiApplication::setQuitOnLastWindowClosed(false);

    // Before the engine, which takes its time.
    auto program = std::make_unique<OnlyProgram>(
            platform::runtimeFolder(),
            platform::desktopName(QProcessEnvironment::systemEnvironment(),
                                  QGuiApplication::platformName()));
    const QStringList arguments = QCoreApplication::arguments().sliced(1);
    StartAddress start = startAddress(arguments);
    start.started = platform::startMoment();
    const StartRequest request{start.notAnAddress.isEmpty() ? arguments.join(u' ')
                                                            : start.notAnAddress,
                               platform::activation(), platform::startMoment()};
    if (!program->claim()) {
        const Outcome outcome = handOver(*program, request);
        if (outcome != Outcome::OwnTurn)
            return outcome == Outcome::Taken ? 0 : 3;
    }

    Engine engine;
    if (!engine.start(argc, argv)) {
        std::fputs("Wakaba can't start: the Alloy engine didn't start.\n", stderr);
        // The next start may try it again while this one still says so.
        program.reset();
        return sayThatItCannotStart();
    }

    auto windows = std::make_unique<BrowserWindows>(&engine);
    if (!windows->openInitial(start))
        return 1;
    program->serve([opened = windows.get()](const StartRequest &wanted) {
        StartAddress asked = startAddress({wanted.text});
        asked.started = wanted.started;
        return opened->openFromOutside(asked, wanted.activation);
    });
    QObject::connect(windows.get(), &BrowserWindows::settled, program.get(), &OnlyProgram::goOn);
    // From here on nobody opens anything any more.
    QObject::connect(&app, &QCoreApplication::aboutToQuit, program.get(), &OnlyProgram::leave);
    return runUntilTheEnd(engine, std::move(windows));
}
