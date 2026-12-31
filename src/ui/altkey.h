// SPDX-FileCopyrightText: Copyright 2026 Alex Indigo
// SPDX-License-Identifier: GPL-3.0-or-later

#pragma once

#include <QObject>
#include <QtQmlIntegration/qqmlintegration.h>

namespace wakaba {

// Whether Alt is held, also when it was pressed before anybody asked. The keyboard focus
// doesn't matter, as long as it is in a window of this program.
class AltKey : public QObject
{
    Q_OBJECT
    QML_ELEMENT
    // Only then is held up to date, and nobody else hears of the key itself: Qt closes a menu
    // when it is pressed, to go to a menu bar, which Wakaba doesn't have. Afterwards held
    // stays as it was: a menu closes before it says what was chosen.
    Q_PROPERTY(bool watching READ isWatching WRITE setWatching NOTIFY watchingChanged)
    Q_PROPERTY(bool held READ isHeld NOTIFY heldChanged)

public:
    using QObject::QObject;

    bool isWatching() const { return m_watching; }
    void setWatching(bool watching);
    bool isHeld() const { return m_held; }

    bool eventFilter(QObject *receiver, QEvent *event) override;

signals:
    void watchingChanged();
    void heldChanged();

private:
    void setHeld(bool held);

    bool m_watching = false;
    bool m_held = false;
};

} // namespace wakaba
