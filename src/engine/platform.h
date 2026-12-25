// SPDX-FileCopyrightText: Copyright 2026 Alex Indigo
// SPDX-License-Identifier: GPL-3.0-or-later

#pragma once

#include <QByteArray>
#include <QProcessEnvironment>

// Everything that differs between operating systems. Each system has its own
// platform_<name>.cpp.
namespace wakaba::platform {

// The windowing system the engine talks to. Nothing it draws is shown there.
QByteArray displayBackend(const QProcessEnvironment &environment);

// To be called before the application object is made. Stops graphics drivers
// from storing compiled shaders in the user's cache directory, and keeps Qt's
// event loop apart from the one the engine expects.
void prepareProcess();

// Handles what the system sent to the engine, like another program asking for
// copied text. Does not wait.
void handleEngineEvents();

} // namespace wakaba::platform
