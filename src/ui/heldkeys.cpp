// SPDX-FileCopyrightText: Copyright 2027 Alex Indigo
// SPDX-License-Identifier: GPL-3.0-or-later

#include "heldkeys.h"

#include <QGuiApplication>
#include <QKeyEvent>
#include <QPointer>

#include <algorithm>

namespace wakaba {

namespace {

bool isWatched(int key)
{
    // Which of them Super is depends on the desktop.
    return key == Qt::Key_Alt || key == Qt::Key_Meta || key == Qt::Key_Super_L
            || key == Qt::Key_Super_R;
}

} // namespace

HeldKeys &HeldKeys::instance()
{
    static QPointer<HeldKeys> keys;
    if (!keys)
        keys = new HeldKeys(qApp);
    return *keys;
}

HeldKeys::HeldKeys(QObject *parent) : QObject(parent)
{
    qApp->installEventFilter(this);
    look();
}

bool HeldKeys::isAltHeld() const
{
    return m_altBefore || std::find(m_down.cbegin(), m_down.cend(), true) != m_down.cend();
}

void HeldKeys::look()
{
    const auto modifiers = QGuiApplication::queryKeyboardModifiers();
    m_down.clear();
    m_altBefore = modifiers.testFlag(Qt::AltModifier);
    m_superBefore = modifiers.testFlag(Qt::MetaModifier);
    emit changed();
}

void HeldKeys::forget()
{
    m_down.clear();
    m_altBefore = m_superBefore = false;
    emit changed();
}

void HeldKeys::note(const QKeyEvent &event)
{
    const quint32 place = event.nativeScanCode() ? event.nativeScanCode() : quint32(event.key());
    if (event.type() == QEvent::KeyPress)
        m_down.insert(place, event.key() == Qt::Key_Alt);
    else if (!m_down.remove(place)) {
        // With Shift, Alt can be called Meta, too: then it could be either of them.
        const bool both = m_altBefore && m_superBefore;
        const bool isAlt = event.key() == Qt::Key_Alt;
        const bool isEither =
                event.key() == Qt::Key_Meta && event.modifiers().testFlag(Qt::ShiftModifier);
        m_altBefore = both && !isAlt && !isEither;
        m_superBefore = both && isAlt;
    }
    emit changed();
}

bool HeldKeys::eventFilter(QObject *receiver, QEvent *event)
{
    switch (event->type()) {
    case QEvent::KeyPress:
    case QEvent::KeyRelease: {
        const auto &key = *static_cast<QKeyEvent *>(event);
        if (!isWatched(key.key()))
            break;
        note(key);
        return m_taking > 0 && key.key() == Qt::Key_Alt;
    }
    // Another program hears that it is let go.
    case QEvent::FocusOut:
        if (receiver->isWindowType())
            forget();
        break;
    case QEvent::FocusIn:
        if (receiver->isWindowType())
            look();
        break;
    default:
        break;
    }
    return false;
}

} // namespace wakaba
