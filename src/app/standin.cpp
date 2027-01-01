// SPDX-FileCopyrightText: Copyright 2026 Alex Indigo
// SPDX-License-Identifier: GPL-3.0-or-later

#include "standin.h"

#include "browserwindows.h"
#include "busservice.h"
#include "computersettings.h"
#include "placelist.h"
#include "platform.h"
#include "profileregistry.h"
#include "startwakaba.h"

#include <QCoreApplication>
#include <QProcessEnvironment>
#include <QTimer>

#include <chrono>

namespace wakaba {

using namespace Qt::StringLiterals;
using namespace std::chrono_literals;

namespace {

// A program that shows the places asks for the pictures right after the list.
constexpr auto patience = 10s;

} // namespace

int answerInstead(int argc, char **argv)
{
    const auto environment = platform::environmentForOthers();
    QCoreApplication app(argc, argv);
    // It decides where the profiles are.
    QCoreApplication::setApplicationName(u"wakaba"_s);
    const QString folder = BrowserWindows::usualFolder();
    const ProfileRegistry registry(folder);
    const ComputerSettings computer(folder);
    const PlaceList places(registry, computer);
    QTimer silence;
    silence.setSingleShot(true);
    silence.setInterval(patience);
    // Those who asked for something to be opened and have no answer yet. The Wakaba that was
    // started for the first of them takes the name before it has answered all.
    int waiting = 0;
    bool isReplaced = false;
    const auto endWhenDone = [&] {
        if (waiting == 0 && (isReplaced || !silence.isActive()))
            QCoreApplication::quit();
    };
    BusService service(
            places,
            [&](const StartRequest &request, const BusService::Answered &answered) {
                ++waiting;
                auto *start = new WakabaStart(request, environment, &app);
                QObject::connect(start, &WakabaStart::answered, &app,
                                 [&, start, answered](std::optional<Answer> answer) {
                                     answered(answer);
                                     start->deleteLater();
                                     --waiting;
                                     silence.start();
                                     endWhenDone();
                                 });
            },
            BusService::Role::StandIn);
    if (!service.hasName())
        return 0;
    QObject::connect(&silence, &QTimer::timeout, &app, endWhenDone);
    QObject::connect(&service, &BusService::asked, &silence, qOverload<>(&QTimer::start));
    QObject::connect(&service, &BusService::replaced, &app, [&] {
        isReplaced = true;
        endWhenDone();
    });
    silence.start();
    return QCoreApplication::exec();
}

} // namespace wakaba
