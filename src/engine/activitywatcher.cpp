// SPDX-FileCopyrightText: Copyright 2026 Alex Indigo
// SPDX-License-Identifier: GPL-3.0-or-later

#include "activitywatcher.h"

#include <QCoreApplication>
#include <QEvent>
#include <QQuickItem>
#include <QQuickWindow>

#include <utility>

namespace wakaba {

namespace {

bool isActivity(QEvent::Type type)
{
    switch (type) {
    case QEvent::KeyPress:
    case QEvent::MouseButtonPress:
    case QEvent::MouseButtonRelease:
    case QEvent::MouseMove:
    case QEvent::Wheel:
    case QEvent::TouchBegin:
    case QEvent::TouchUpdate:
    case QEvent::InputMethod:
        return true;
    default:
        return false;
    }
}

} // namespace

// The whole application is watched, because input methods write to the control that
// has the focus and not to its window.
ActivityWatcher::ActivityWatcher(QWindow *window, std::function<void()> active, QObject *parent)
    : QObject(parent), m_window(window), m_active(std::move(active))
{
    QCoreApplication::instance()->installEventFilter(this);
}

bool ActivityWatcher::eventFilter(QObject *receiver, QEvent *event)
{
    if (isActivity(event->type())) {
        const auto *item = qobject_cast<QQuickItem *>(receiver);
        if (receiver == m_window || (item && item->window() == m_window))
            m_active();
    }
    return false;
}

} // namespace wakaba
