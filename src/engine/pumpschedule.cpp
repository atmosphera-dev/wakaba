// SPDX-FileCopyrightText: Copyright 2026 Alex Indigo
// SPDX-License-Identifier: GPL-3.0-or-later

#include "pumpschedule.h"

#include <algorithm>

namespace wakaba {

using namespace std::chrono_literals;

void PumpSchedule::request(TimePoint now, std::chrono::milliseconds delay)
{
    const TimePoint when = now + std::clamp(delay, 0ms, maxWait);
    m_due = m_due ? std::min(*m_due, when) : when;
}

bool PumpSchedule::begin(TimePoint now)
{
    if (m_runningSince)
        return false;
    m_runningSince = now;
    m_due.reset();
    return true;
}

void PumpSchedule::end(TimePoint now)
{
    const bool cutShort = now - *m_runningSince >= fullRun;
    m_runningSince.reset();
    request(now, cutShort ? 0ms : maxWait);
}

std::optional<PumpSchedule::TimePoint> PumpSchedule::due() const
{
    return m_runningSince ? std::nullopt : m_due;
}

} // namespace wakaba
