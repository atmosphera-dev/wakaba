// SPDX-FileCopyrightText: Copyright 2026 Alex Indigo
// SPDX-License-Identifier: GPL-3.0-or-later

#pragma once

#include <memory>

namespace wakaba {

class BrowserWindows;
class BusService;
class Engine;
class OnlyProgram;

// Runs the program until its last window is closed or the user's session ends, and then stops
// the engine. At the end of the session nobody is asked anything, but profiles are locked and
// saved like always. Returns the exit code.
int runUntilTheEnd(Engine &engine, std::unique_ptr<BrowserWindows> windows);

// From here on this program opens nothing any more. Whoever has asked for something on the bus
// and got no answer yet is told so before this returns.
void leaveToTheNext(OnlyProgram &program, BusService &service);

} // namespace wakaba
