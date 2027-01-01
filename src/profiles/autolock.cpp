// SPDX-FileCopyrightText: Copyright 2026 Alex Indigo
// SPDX-License-Identifier: GPL-3.0-or-later

#include "autolock.h"

#include <algorithm>
#include <iterator>

using namespace Qt::StringLiterals;
using namespace std::chrono_literals;

namespace wakaba {

namespace {

struct Choice
{
    AutoLockTime time;
    QLatin1StringView text;
    // Zero for Never.
    std::chrono::minutes length;
};

constexpr Choice choices[] = {
        {AutoLockTime::OneMinute, "1m"_L1, 1min},
        {AutoLockTime::TwoMinutes, "2m"_L1, 2min},
        {AutoLockTime::FiveMinutes, "5m"_L1, 5min},
        {AutoLockTime::TenMinutes, "10m"_L1, 10min},
        {AutoLockTime::FifteenMinutes, "15m"_L1, 15min},
        {AutoLockTime::ThirtyMinutes, "30m"_L1, 30min},
        {AutoLockTime::OneHour, "1h"_L1, 1h},
        {AutoLockTime::TwoHours, "2h"_L1, 2h},
        {AutoLockTime::FourHours, "4h"_L1, 4h},
        {AutoLockTime::EightHours, "8h"_L1, 8h},
        {AutoLockTime::Never, "never"_L1, 0min},
};

constexpr QLatin1StringView on = "on"_L1;
constexpr QLatin1StringView off = "off"_L1;

const Choice &choiceOf(AutoLockTime time)
{
    const auto found = std::find_if(std::begin(choices), std::end(choices),
                                    [&](const Choice &choice) { return choice.time == time; });
    Q_ASSERT(found != std::end(choices));
    return *found;
}

} // namespace

QList<AutoLockTime> autoLockTimes()
{
    QList<AutoLockTime> times;
    for (const Choice &choice : choices)
        times.append(choice.time);
    return times;
}

std::optional<std::chrono::milliseconds> toMilliseconds(AutoLockTime time)
{
    if (time == AutoLockTime::Never)
        return std::nullopt;
    return choiceOf(time).length;
}

int toMinutes(AutoLockTime time)
{
    return int(choiceOf(time).length.count());
}

std::optional<AutoLockTime> autoLockTimeFromMinutes(int minutes)
{
    const auto found =
            std::find_if(std::begin(choices), std::end(choices),
                         [&](const Choice &choice) { return choice.length.count() == minutes; });
    return found == std::end(choices) ? std::nullopt : std::optional(found->time);
}

QString autoLockTimeToText(AutoLockTime time)
{
    return choiceOf(time).text;
}

AutoLockTime autoLockTimeFromText(const QString &text)
{
    const auto found = std::find_if(std::begin(choices), std::end(choices),
                                    [&](const Choice &choice) { return choice.text == text; });
    return found == std::end(choices) ? AutoLock().time : found->time;
}

QString withComputerToText(bool withComputer)
{
    return withComputer ? on : off;
}

bool withComputerFromText(const QString &text)
{
    if (text == on)
        return true;
    return text == off ? false : AutoLock().withComputer;
}

} // namespace wakaba
