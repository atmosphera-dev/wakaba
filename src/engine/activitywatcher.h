// SPDX-FileCopyrightText: Copyright 2026 Alex Indigo
// SPDX-License-Identifier: GPL-3.0-or-later

#pragma once

#include <QObject>

#include <functional>

QT_BEGIN_NAMESPACE
class QWindow;
QT_END_NAMESPACE

namespace wakaba {

// Tells when the kid does something in a window: with the mouse, a finger, the
// keyboard or an input method. What the window does by itself doesn't count.
class ActivityWatcher : public QObject
{
    Q_OBJECT

public:
    ActivityWatcher(QWindow *window, std::function<void()> active, QObject *parent = nullptr);

    bool eventFilter(QObject *receiver, QEvent *event) override;

private:
    QWindow *const m_window;
    const std::function<void()> m_active;
};

} // namespace wakaba
