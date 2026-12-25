// SPDX-FileCopyrightText: Copyright 2026 Alex Indigo
// SPDX-License-Identifier: GPL-3.0-or-later

#include "messagepump.h"

#include <algorithm>

namespace wakaba {

using std::chrono::steady_clock;

MessagePump::MessagePump(std::function<void()> work, QObject *parent)
    : QObject(parent), m_work(std::move(work)), m_timer(this)
{
    m_timer.setSingleShot(true);
    m_timer.setTimerType(Qt::PreciseTimer);
    connect(&m_timer, &QTimer::timeout, this, &MessagePump::run);
}

void MessagePump::scheduleWork(std::chrono::milliseconds delay)
{
    const auto now = steady_clock::now();
    QMetaObject::invokeMethod(
            this,
            [this, now, delay] {
                m_schedule.request(now, delay);
                startTimer();
            },
            Qt::QueuedConnection);
}

void MessagePump::run()
{
    if (!m_schedule.begin(steady_clock::now()))
        return;
    m_work();
    m_schedule.end(steady_clock::now());
    startTimer();
}

// Work always starts from the timer, never from the posted request itself: Qt
// handles posted events until none is left, so a busy page would keep
// everything else waiting.
void MessagePump::startTimer()
{
    const auto due = m_schedule.due();
    if (!due)
        return;
    const auto wait = std::chrono::ceil<std::chrono::milliseconds>(*due - steady_clock::now());
    m_timer.start(std::max(wait, std::chrono::milliseconds::zero()));
}

} // namespace wakaba
