// SPDX-FileCopyrightText: Copyright 2026 Alex Indigo
// SPDX-License-Identifier: GPL-3.0-or-later

#pragma once

#include <QList>
#include <QString>

#include <chrono>
#include <optional>

namespace wakaba {

// How long a profile stays unlocked without use.
enum class AutoLockTime {
    OneMinute,
    TwoMinutes,
    FiveMinutes,
    TenMinutes,
    FifteenMinutes,
    ThirtyMinutes,
    OneHour,
    TwoHours,
    FourHours,
    EightHours,
    Never,
};

// When a profile locks by itself. This is a setting of the profile and is kept
// inside it, encrypted.
struct AutoLock
{
    AutoLockTime time = AutoLockTime::FifteenMinutes;
    // Also when the computer sleeps, its screen is locked, or another user takes over.
    bool withComputer = true;

    bool operator==(const AutoLock &) const = default;
};

// Every choice, from the shortest to Never.
QList<AutoLockTime> autoLockTimes();

// Returns nothing for Never.
std::optional<std::chrono::milliseconds> toMilliseconds(AutoLockTime time);

// The same in minutes, as the interface has it: 0 for Never.
int toMinutes(AutoLockTime time);
// Returns nothing for a length that is not one of the choices.
std::optional<AutoLockTime> autoLockTimeFromMinutes(int minutes);

// How the two values are stored. Reading any other text gives the default.
QString autoLockTimeToText(AutoLockTime time);
AutoLockTime autoLockTimeFromText(const QString &text);
QString withComputerToText(bool withComputer);
bool withComputerFromText(const QString &text);

} // namespace wakaba
