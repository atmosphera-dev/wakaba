// SPDX-FileCopyrightText: Copyright 2026 Alex Indigo
// SPDX-License-Identifier: GPL-3.0-or-later

#pragma once

#include <chrono>
#include <optional>

namespace wakaba {

// Decides when the engine's work runs next. The time always comes from the
// caller. The engine asks for work, but not reliably enough to wait for it: it
// says nothing when a run leaves work behind, and expects to be called anyway.
class PumpSchedule
{
public:
    using TimePoint = std::chrono::steady_clock::time_point;

    // The longest time without a run.
    static constexpr std::chrono::milliseconds maxWait{33};
    // The engine ends a run after this long, whether or not it is done.
    static constexpr std::chrono::milliseconds fullRun{10};

    // Asks for a run after delay; an earlier run already planned stays.
    void request(TimePoint now, std::chrono::milliseconds delay);

    // Call around each run. begin() is false while another run is active, which
    // happens when something inside that run starts an event loop of its own.
    bool begin(TimePoint now);
    void end(TimePoint now);

    // When the next run is due; nothing during a run.
    std::optional<TimePoint> due() const;

private:
    std::optional<TimePoint> m_due;
    std::optional<TimePoint> m_runningSince;
};

} // namespace wakaba
