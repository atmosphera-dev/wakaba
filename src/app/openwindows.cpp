// SPDX-FileCopyrightText: Copyright 2026 Alex Indigo
// SPDX-License-Identifier: GPL-3.0-or-later

#include "openwindows.h"

#include <QGuiApplication>
#include <QVariant>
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
    if (window->metaObject()->indexOfSignal("closeReady()") >= 0)
        connect(window, SIGNAL(closeReady()), this, SLOT(ready()));
    if (window->metaObject()->indexOfSignal("closeRequested()") >= 0) {
        window->setProperty("managedClosing", true);
        connect(window, SIGNAL(closeRequested()), this, SLOT(requestClose()));
    }
}

void OpenWindows::requestClose()
{
    auto *window = qobject_cast<QWindow *>(sender());
    if (!m_windows.contains(window))
        return;
    if (m_closing && m_closing != window) {
        if (!m_quitting && !m_pending.contains(window))
            m_pending.append(window);
        bringForward(m_closing);
        return;
    }
    m_closing = window;
    // This request arrives from inside the window's close event. Re-entering close()
    // there is ignored by Qt; let that event finish before asking.
    QMetaObject::invokeMethod(window, "prepareClose", Qt::QueuedConnection);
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
    m_prepared.clear();
    m_committing = false;
    m_pending.clear();
    if (m_closing) {
        bringForward(m_closing);
        return;
    }
    closeNext();
}

void OpenWindows::closeNext()
{
    if (m_committing)
        return;
    if (!m_quitting) {
        if (!m_closing && !m_pending.isEmpty()) {
            m_closing = m_pending.takeFirst();
            QMetaObject::invokeMethod(m_closing, "prepareClose");
        }
        return;
    }
    QList<QWindow *> remaining = m_windows;
    for (QWindow *window : std::as_const(m_prepared))
        remaining.removeOne(window);
    m_closing = nextToClose(remaining, QGuiApplication::focusWindow());
    if (m_closing) {
        if (m_closing->metaObject()->indexOfMethod("prepareClose()") >= 0)
            QMetaObject::invokeMethod(m_closing, "prepareClose");
        else
            m_closing->close();
        return;
    }
    m_committing = true;
    const auto prepared = std::exchange(m_prepared, {});
    for (QWindow *window : prepared)
        QMetaObject::invokeMethod(window, "finishClose");
}

void OpenWindows::ready()
{
    auto *window = qobject_cast<QWindow *>(sender());
    if (window != m_closing || m_prepared.contains(window))
        return;
    if (!m_quitting) {
        m_closing = nullptr;
        QMetaObject::invokeMethod(window, "finishClose");
        QMetaObject::invokeMethod(this, &OpenWindows::closeNext, Qt::QueuedConnection);
        return;
    }
    m_prepared.append(window);
    m_closing = nullptr;
    QMetaObject::invokeMethod(this, &OpenWindows::closeNext, Qt::QueuedConnection);
}

void OpenWindows::remove(QWindow *window)
{
    if (!m_windows.removeOne(window))
        return;
    m_prepared.removeOne(window);
    m_pending.removeOne(window);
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
    m_committing = false;
    m_prepared.clear();
    m_pending.clear();
    for (QWindow *window : std::as_const(m_windows)) {
        if (window->metaObject()->indexOfMethod("resetClose()") >= 0)
            QMetaObject::invokeMethod(window, "resetClose");
    }
}

void OpenWindows::showAsking()
{
    if (auto *window = qobject_cast<QWindow *>(sender()))
        bringForward(window);
}

} // namespace wakaba
