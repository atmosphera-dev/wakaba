// SPDX-FileCopyrightText: Copyright 2026 Alex Indigo
// SPDX-License-Identifier: GPL-3.0-or-later

#pragma once

#include <QString>

#include <optional>

namespace wakaba {

// The longest handle, counted in Unicode characters.
inline constexpr int longestHandle = 32;

// The handle as it is stored: without space around it, and with one spelling for
// letters that Unicode can write in two ways. Returns nothing if the text can't be
// a handle: nothing visible in it, too long, or with line breaks, control
// characters or characters that turn the direction of the text around it.
std::optional<QString> cleanHandle(const QString &text);

// Whether two clean handles differ in nothing but case.
bool isSameHandle(const QString &a, const QString &b);

} // namespace wakaba
