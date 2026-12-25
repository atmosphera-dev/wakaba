// SPDX-FileCopyrightText: Copyright 2026 Alex Indigo
// SPDX-License-Identifier: GPL-3.0-or-later

#pragma once

#include "pumpschedule.h"

#include <QObject>
#include <QTimer>

#include <functional>

namespace wakaba {

// Runs the engine's work inside Qt's event loop, on the thread it lives in.
class MessagePump : public QObject
{
    Q_OBJECT

public:
    explicit MessagePump(std::function<void()> work, QObject *parent = nullptr);

    // Can be called from any thread, also from inside the work.
    void scheduleWork(std::chrono::milliseconds delay);

private:
    void run();
    void startTimer();

    std::function<void()> m_work;
    PumpSchedule m_schedule;
    QTimer m_timer;
};

} // namespace wakaba
