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

void MessagePump::watch(int fileDescriptor)
{
    const auto &source = m_sources.emplace_back(
            std::make_unique<QSocketNotifier>(fileDescriptor, QSocketNotifier::Read));
    source->setEnabled(m_listening);
    connect(source.get(), &QSocketNotifier::activated, this, &MessagePump::dataArrived);
}

void MessagePump::stopWatching()
{
    m_sources.clear();
}

// The data stays there until the work reads it, which can take until an event
// loop inside the current run ends. Qt would report it all that time.
void MessagePump::dataArrived()
{
    listen(false);
    m_schedule.request(steady_clock::now(), std::chrono::milliseconds::zero());
    startTimer();
}

void MessagePump::listen(bool enabled)
{
    if (m_listening == enabled)
        return;
    m_listening = enabled;
    for (const auto &source : m_sources)
        source->setEnabled(enabled);
}

void MessagePump::run()
{
    if (!m_schedule.begin(steady_clock::now()))
        return;
    m_work();
    m_schedule.end(steady_clock::now());
    listen(true);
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
