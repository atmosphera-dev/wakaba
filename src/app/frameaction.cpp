// SPDX-FileCopyrightText: Copyright 2026 Alex Indigo
// SPDX-License-Identifier: GPL-3.0-or-later

#include "frameaction.h"

#include <QQuickWindow>

#include <utility>

namespace wakaba {

FrameAction::FrameAction(QQuickWindow *window, std::function<void()> work)
    : QObject(window), m_work(std::move(work))
{
    // Both notifications are queued to this GUI-thread receiver in emission
    // order. Never access controller state on the scene graph's thread.
    connect(window, &QQuickWindow::afterSynchronizing, this, &FrameAction::synchronized,
            Qt::ConnectionType(Qt::QueuedConnection | Qt::SingleShotConnection));
    connect(window, &QQuickWindow::afterFrameEnd, this, &FrameAction::frameEnded,
            Qt::QueuedConnection);
    window->update();
}

void FrameAction::synchronized()
{
    m_synchronized = true;
}

void FrameAction::frameEnded()
{
    if (!m_synchronized || !m_work)
        return;
    auto work = std::exchange(m_work, {});
    deleteLater();
    work();
}

} // namespace wakaba
