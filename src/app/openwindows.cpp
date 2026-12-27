// SPDX-FileCopyrightText: Copyright 2026 Alex Indigo
// SPDX-License-Identifier: GPL-3.0-or-later

#include "openwindows.h"

#include <QGuiApplication>
#include <QWindow>

#include <utility>

namespace wakaba {

QWindow *nextToClose(const QList<QWindow *> &windows, QWindow *used)
{
    if (windows.contains(used))
        return used;
    return windows.isEmpty() ? nullptr : windows.back();
}

void bringForward(QWindow *window)
{
    window->setWindowStates(window->windowStates() & ~Qt::WindowMinimized);
    window->raise();
    window->requestActivate();
}

OpenWindows::~OpenWindows()
{
    // Nobody is told any more.
    const auto windows = std::exchange(m_windows, {});
    qDeleteAll(windows);
}

void OpenWindows::add(QWindow *window)
{
    m_windows.append(window);
    connect(window, &QWindow::visibleChanged, this, [this, window](bool visible) {
        if (!visible)
            remove(window);
    });
    // They may be made in QML, where only the names are known.
    connect(window, SIGNAL(stayed()), this, SLOT(stay()));
    connect(window, SIGNAL(closingAsked()), this, SLOT(showAsking()));
}

void OpenWindows::quit()
{
    // Asked again: the question that waits may be behind another window.
    if (m_quitting) {
        if (m_closing)
            bringForward(m_closing);
        return;
    }
    m_quitting = true;
    closeNext();
}

void OpenWindows::closeNext()
{
    if (!m_quitting)
        return;
    m_closing = nextToClose(m_windows, QGuiApplication::focusWindow());
    if (m_closing)
        m_closing->close();
}

void OpenWindows::remove(QWindow *window)
{
    if (!m_windows.removeOne(window))
        return;
    // It is still busy with closing.
    window->deleteLater();
    const bool wasNext = window == m_closing;
    if (wasNext)
        m_closing = nullptr;
    if (m_windows.isEmpty()) {
        m_quitting = false;
        emit allClosed();
    } else if (wasNext) {
        QMetaObject::invokeMethod(this, &OpenWindows::closeNext, Qt::QueuedConnection);
    }
}

void OpenWindows::stay()
{
    m_quitting = false;
    m_closing = nullptr;
}

void OpenWindows::showAsking()
{
    if (auto *window = qobject_cast<QWindow *>(sender()))
        bringForward(window);
}

} // namespace wakaba
