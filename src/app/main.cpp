// SPDX-FileCopyrightText: Copyright 2026 Alex Indigo
// SPDX-License-Identifier: GPL-3.0-or-later

#include "browserwindows.h"
#include "busservice.h"
#include "computersettings.h"
#include "engine.h"
#include "onlyprogram.h"
#include "place.h"
#include "placelist.h"
#include "platform.h"
#include "problemwindow.h"
#include "profileregistry.h"
#include "standin.h"
#include "startaddress.h"
#include "startwakaba.h"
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
    // The other one has no such place.
    Refused,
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
    QObject::connect(&handing, &HandingOver::refused, &waiting, [&] { end(Outcome::Refused); });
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

// Returns when the kid has read it.
void say(ProblemWindow::Problem what)
{
    const ProblemWindow problem(what);
    if (!problem.window())
        return;
    QObject::connect(&problem, &ProblemWindow::dismissed, qApp, [] { QCoreApplication::exit(); });
    QGuiApplication::exec();
}

int sayThatPlaceIsUnknown(HandedRequest *handed)
{
    // Whoever has handed it says so.
    if (handed) {
        handed->answer(Answer::UnknownPlace);
        return 4;
    }
    std::fputs("Wakaba has no such profile.\n", stderr);
    say(ProblemWindow::Problem::UnknownPlace);
    return 4;
}

} // namespace

int main(int argc, char **argv)
{
    if (argc == 2 && qstrcmp(argv[1], standInOption) == 0) {
        platform::prepareProcess();
        return answerInstead(argc, argv);
    }

    if (const auto exitCode = Engine::runHelperProcess(argc, argv))
        return *exitCode;

    // First of all: from here on nobody else can read what this one was started with.
    platform::StartArguments arguments(argc, argv);

    // Early, because the other one may be waiting to end.
    StartRequest request;
    std::unique_ptr<HandedRequest> handed;
    if (arguments.count() == 2 && qstrcmp(arguments.list()[1], handedRequestOption) == 0) {
        handed = std::make_unique<HandedRequest>();
        auto taken = handed->take();
        if (!taken)
            return 3;
        request = *std::move(taken);
    }

    // For a Wakaba that this one starts. Some of it changes from here on.
    const auto usualEnvironment = platform::environmentForOthers();

    // Wakaba leaves nothing on disk that the user didn't ask for.
    platform::prepareProcess();
    QCoreApplication::setAttribute(Qt::AA_DisableShaderDiskCache);

    QGuiApplication app(arguments.count(), arguments.list());
    QCoreApplication::setApplicationName(QStringLiteral("wakaba"));
    QGuiApplication::setApplicationDisplayName(QStringLiteral("Wakaba"));
    QGuiApplication::setQuitOnLastWindowClosed(false);

    // Before the engine, which takes its time.
    auto program = std::make_unique<OnlyProgram>(
            platform::runtimeFolder(),
            platform::desktopName(QProcessEnvironment::systemEnvironment(),
                                  QGuiApplication::platformName()));
    if (!handed) {
        request = startRequest(QCoreApplication::arguments().sliced(1));
        request.activation = platform::activation();
        request.started = platform::startMoment();
    }
    // Qt has taken its own options by now, and the engine needs none.
    arguments.wipe();
    // A Wakaba that runs already wouldn't even answer.
    if (request.place.toUtf8().size() > StartRequest::longestPlace)
        return sayThatPlaceIsUnknown(handed.get());
    if (!program->claim()) {
        const Outcome outcome = handOver(*program, request);
        if (outcome == Outcome::Refused)
            return sayThatPlaceIsUnknown(handed.get());
        if (outcome == Outcome::Taken && handed)
            handed->answer(Answer::Done);
        if (outcome != Outcome::OwnTurn)
            return outcome == Outcome::Taken ? 0 : 3;
    }
    if (!request.place.isEmpty()
        && !placeIn(ProfileRegistry(BrowserWindows::usualFolder()), request.place)) {
        // Others don't have to wait until this is read.
        program.reset();
        return sayThatPlaceIsUnknown(handed.get());
    }

    Engine engine;
    if (!engine.start(arguments.count(), arguments.list())) {
        std::fputs("Wakaba can't start: the Alloy engine didn't start.\n", stderr);
        // The next start may try it again while this one still says so.
        program.reset();
        handed.reset();
        say(ProblemWindow::Problem::CannotStart);
        return 1;
    }

    auto windows = std::make_unique<BrowserWindows>(&engine);
    platform::setActivation(request.activation);
    const bool isOpen = windows->openInitial(startAddressOf(request));
    platform::setActivation({});
    // From here on only the place has the address.
    request = {};
    if (!isOpen)
        return 1;
    if (handed)
        handed->answer(Answer::Done);
    handed.reset();
    program->serve([opened = windows.get()](const StartRequest &wanted) {
        // It would end with this one. The next one opens it.
        if (platform::isAskedToEnd())
            return Answer::Later;
        return opened->openFromOutside(startAddressOf(wanted), wanted.activation);
    });
    QObject::connect(windows.get(), &BrowserWindows::settled, program.get(), &OnlyProgram::goOn);

    // The same for other programs, which can name the place.
    const PlaceList places(windows->sessions()->registry(), *windows->computer());
    BusService service(
            places,
            [&](const StartRequest &wanted, const BusService::Answered &answered) {
                program->ask(wanted, [=, &usualEnvironment](std::optional<Answer> answer) {
                    // This one is ending. The next one waits for that.
                    if (!answer && WakabaStart(wanted, usualEnvironment).waitUntilTaken())
                        answer = Answer::Done;
                    answered(answer);
                });
            },
            BusService::Role::Browser);

    // From here on nobody opens anything any more.
    QObject::connect(&app, &QCoreApplication::aboutToQuit, program.get(),
                     [&] { leaveToTheNext(*program, service); });
    return runUntilTheEnd(engine, std::move(windows));
}
