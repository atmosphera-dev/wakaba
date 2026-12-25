// SPDX-FileCopyrightText: Copyright 2026 Alex Indigo
// SPDX-License-Identifier: GPL-3.0-or-later

#pragma once

#include <QStringList>
#include <QUrl>

#include <optional>

namespace wakaba {

// The page to open first, from the program's arguments without its name. The
// address is empty when none was given; nothing is returned when the arguments
// can't be used.
std::optional<QUrl> startAddress(const QStringList &arguments);

} // namespace wakaba
