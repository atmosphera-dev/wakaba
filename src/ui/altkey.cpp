// SPDX-FileCopyrightText: Copyright 2026 Alex Indigo
// SPDX-License-Identifier: GPL-3.0-or-later

#include "altkey.h"

#include <QGuiApplication>
#include <QKeyEvent>

#include <utility>

namespace wakaba {

namespace {

bool isHeldNow()
{
    return QGuiApplication::queryKeyboardModifiers().testFlag(Qt::AltModifier);
}

} // namespace

void AltKey::setWatching(bool watching)
{
    if (std::exchange(m_watching, watching) == watching)
        return;
    if (watching)
        qApp->installEventFilter(this);
    else
        qApp->removeEventFilter(this);
    if (watching)
        setHeld(isHeldNow());
    emit watchingChanged();
}

bool AltKey::eventFilter(QObject *receiver, QEvent *event)
{
    switch (event->type()) {
    case QEvent::KeyPress:
    case QEvent::KeyRelease:
        // The modifiers of the event are those from before it.
        if (static_cast<QKeyEvent *>(event)->key() != Qt::Key_Alt)
            break;
        setHeld(event->type() == QEvent::KeyPress);
        return true;
    // Another program hears that it is let go.
    case QEvent::FocusOut:
        if (receiver->isWindowType())
            setHeld(false);
        break;
    case QEvent::FocusIn:
        if (receiver->isWindowType())
            setHeld(isHeldNow());
        break;
    default:
        break;
    }
    return false;
}

void AltKey::setHeld(bool held)
{
    if (std::exchange(m_held, held) != held)
        emit heldChanged();
}

} // namespace wakaba
