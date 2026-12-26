// SPDX-FileCopyrightText: Copyright 2026 Alex Indigo
// SPDX-License-Identifier: GPL-3.0-or-later

#pragma once

#include "pumpschedule.h"

#include <QObject>
#include <QSocketNotifier>
#include <QTimer>

#include <functional>
#include <memory>
#include <vector>

namespace wakaba {

// Runs the engine's work inside Qt's event loop, on the thread it lives in.
class MessagePump : public QObject
{
    Q_OBJECT

public:
    explicit MessagePump(std::function<void()> work, QObject *parent = nullptr);

    // Can be called from any thread, also from inside the work.
    void scheduleWork(std::chrono::milliseconds delay);

    // Also runs the work as soon as there is something to read here. The work
    // has to read it, or it runs again and again.
    void watch(int fileDescriptor);
    // To be called before the file descriptors are closed.
    void stopWatching();

private:
    void run();
    void dataArrived();
    void listen(bool enabled);
    void startTimer();

    std::function<void()> m_work;
    PumpSchedule m_schedule;
    QTimer m_timer;
    std::vector<std::unique_ptr<QSocketNotifier>> m_sources;
    bool m_listening = true;
};

} // namespace wakaba
