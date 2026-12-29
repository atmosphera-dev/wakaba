// SPDX-FileCopyrightText: Copyright 2026 Alex Indigo
// SPDX-License-Identifier: GPL-3.0-or-later

#include "untiltheend.h"

#include "browserwindows.h"
#include "engine.h"
#include "platform.h"

#include <QGuiApplication>

namespace wakaba {

int runUntilTheEnd(Engine &engine, std::unique_ptr<BrowserWindows> windows)
{
    QGuiApplication::setQuitOnLastWindowClosed(false);
    QObject::connect(windows->windows(), &OpenWindows::allClosed, qApp,
                     [] { QCoreApplication::exit(); });
    platform::whenAskedToEnd(windows.get(), [] { QCoreApplication::exit(); });
    const int exitCode = QGuiApplication::exec();
    // Nobody is asked here: that only happens when a window is closed.
    windows.reset();
    engine.stop();
    return exitCode;
}

} // namespace wakaba
