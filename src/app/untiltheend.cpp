// SPDX-FileCopyrightText: Copyright 2026 Alex Indigo
// SPDX-License-Identifier: GPL-3.0-or-later

#include "untiltheend.h"

#include "browserwindows.h"
#include "busservice.h"
#include "engine.h"
#include "onlyprogram.h"
#include "platform.h"

#include <QGuiApplication>

namespace wakaba {

int runUntilTheEnd(Engine &engine, std::unique_ptr<BrowserWindows> windows)
{
    QGuiApplication::setQuitOnLastWindowClosed(false);
    QObject::connect(windows.get(), &BrowserWindows::allClosed, qApp,
                     [] { QCoreApplication::exit(); });
    platform::whenAskedToEnd(windows.get(), [] { QCoreApplication::exit(); });
    const int exitCode = QGuiApplication::exec();
    // Nobody is asked here: that only happens when a window is closed.
    windows.reset();
    engine.stop();
    return exitCode;
}

void leaveToTheNext(OnlyProgram &program, BusService &service)
{
    // First, because the service still hands on what has arrived until then.
    program.leave();
    service.leave();
}

} // namespace wakaba
