// SPDX-FileCopyrightText: Copyright 2026 Alex Indigo
// SPDX-License-Identifier: GPL-3.0-or-later

#pragma once

#include <QString>

#include <optional>

namespace wakaba {

// The longest handle, counted in Unicode characters.
inline constexpr int longestHandle = 32;

// Why a text can't be the handle of a new profile.
enum class HandleProblem {
    None,
    // There is nothing visible in it.
    Empty,
    TooLong,
    // Line breaks, control characters, or characters that turn the direction of the
    // text around it.
    Unusable,
    // Another profile has it; see ProfileRegistry.
    Taken,
};

// The handle as it is stored: without space around it, and with one spelling for
// letters that Unicode can write in two ways. Returns nothing if the text can't be
// a handle, and says why in problem.
std::optional<QString> cleanHandle(const QString &text, HandleProblem *problem = nullptr);

// Whether two clean handles differ in nothing but case.
bool isSameHandle(const QString &a, const QString &b);

} // namespace wakaba
