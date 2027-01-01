// SPDX-FileCopyrightText: Copyright 2026 Alex Indigo
// SPDX-License-Identifier: GPL-3.0-or-later

#pragma once

namespace wakaba {

// The argument with which the bus starts the program; see the service file.
inline constexpr char standInOption[] = "--dbus-service";

// Answers on the session bus while Wakaba isn't running, and ends a while after the last
// question, or as soon as Wakaba is there. It has no engine and no window, and keeps nobody
// from starting. Returns the exit code.
int answerInstead(int argc, char **argv);

} // namespace wakaba
