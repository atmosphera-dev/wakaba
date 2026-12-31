// SPDX-FileCopyrightText: Copyright 2026 Alex Indigo
// SPDX-License-Identifier: GPL-3.0-or-later

#include "standin.h"

#include "browserwindows.h"
#include "busservice.h"
#include "computersettings.h"
#include "placelist.h"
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
    const auto environment = QProcessEnvironment::systemEnvironment();
    QCoreApplication app(argc, argv);
    // It decides where the profiles are.
    QCoreApplication::setApplicationName(u"wakaba"_s);
    const QString folder = BrowserWindows::usualFolder();
    const ProfileRegistry registry(folder);
    const ComputerSettings computer(folder);
    const PlaceList places(registry, computer);
    BusService service(
            places,
            [&](const StartRequest &request, const BusService::Answered &answered) {
                answered(startWakaba(request, environment) ? std::optional(Answer::Done)
                                                           : std::nullopt);
            },
            BusService::Role::StandIn);
    if (!service.hasName())
        return 0;
    QTimer silence;
    silence.setSingleShot(true);
    silence.setInterval(patience);
    QObject::connect(&silence, &QTimer::timeout, &app, &QCoreApplication::quit);
    QObject::connect(&service, &BusService::asked, &silence, qOverload<>(&QTimer::start));
    QObject::connect(&service, &BusService::replaced, &app, &QCoreApplication::quit);
    silence.start();
    return QCoreApplication::exec();
}

} // namespace wakaba
