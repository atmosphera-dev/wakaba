// SPDX-FileCopyrightText: Copyright 2026 Alex Indigo
// SPDX-License-Identifier: GPL-3.0-or-later

#pragma once

#include "onlyprogram.h"

#include <QProcessEnvironment>

namespace wakaba {

// Starts Wakaba with this request, as another program would. The environment should be the one
// that this program was started with. False when that isn't possible, or when the environment
// names no screen to show a window on.
bool startWakaba(const StartRequest &request, QProcessEnvironment environment);

} // namespace wakaba
