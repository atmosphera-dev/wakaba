// SPDX-FileCopyrightText: Copyright 2026 Alex Indigo
// SPDX-License-Identifier: GPL-3.0-or-later

#include "dialogkeeper.h"

#include "platform.h"

#include <QEvent>
#include <QList>

#include <utility>

namespace wakaba {

namespace {

// Those that are open, the oldest first.
QList<DialogKeeper *> &openKeepers()
{
    static QList<DialogKeeper *> keepers;
    return keepers;
}

QStringList without(QStringList all, const QStringList &others)
{
    all.removeIf([&](const QString &one) { return others.contains(one); });
    return all;
}

} // namespace

DialogKeeper::DialogKeeper(QObject *parent) : QObject(parent) { }

DialogKeeper::~DialogKeeper()
{
    close();
}

void DialogKeeper::open(QObject *dialog, QWindow *window)
{
    close();
    m_dialog = dialog;
    m_window = window;
    if (window)
        window->installEventFilter(this);
    openWhenDrawn();
}

void DialogKeeper::openWhenDrawn()
{
    if (!m_dialog || (m_window && !m_window->isExposed()))
        return;
    stopWaiting();
    m_before = platform::fileRequests();
    // What is new since the last one was opened belongs to that.
    if (!openKeepers().isEmpty()) {
        DialogKeeper *last = openKeepers().last();
        if (!last->m_own)
            last->m_own = without(m_before, last->m_before);
    }
    openKeepers().append(this);
    QMetaObject::invokeMethod(m_dialog, "open");
}

void DialogKeeper::close()
{
    stopWaiting();
    const QPointer<QObject> dialog = std::exchange(m_dialog, nullptr);
    if (!openKeepers().removeOne(this))
        return;
    // An answered dialog has closed itself.
    if (dialog && dialog->property("visible").toBool()) {
        QMetaObject::invokeMethod(dialog, "close");
        platform::closeFileRequests(m_own ? *m_own : without(platform::fileRequests(), m_before));
    }
    m_own.reset();
}

void DialogKeeper::stopWaiting()
{
    if (m_window)
        m_window->removeEventFilter(this);
    m_window = nullptr;
}

bool DialogKeeper::eventFilter(QObject *watched, QEvent *event)
{
    // Not in the middle of drawing.
    if (watched == m_window && event->type() == QEvent::Expose)
        QMetaObject::invokeMethod(this, &DialogKeeper::openWhenDrawn, Qt::QueuedConnection);
    return QObject::eventFilter(watched, event);
}

} // namespace wakaba
