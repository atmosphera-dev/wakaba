// SPDX-FileCopyrightText: Copyright 2027 Alex Indigo
// SPDX-License-Identifier: GPL-3.0-or-later

#pragma once

#include <QHash>
#include <QObject>

class QKeyEvent;

namespace wakaba {

// Whether Alt or Super is held while a window of this program has the keyboard, also when it was
// pressed before anybody asked. There is one for the program, which sees the keys before anybody
// else does: whoever takes one from the others takes it from nobody who only looks.
class HeldKeys : public QObject
{
    Q_OBJECT

public:
    // Needs the application, and ends with it.
    static HeldKeys &instance();

    bool isAltHeld() const;
    // Alt or Super.
    bool isAnyHeld() const { return !m_down.isEmpty() || m_altBefore || m_superBefore; }

    // From now on nobody else hears of Alt itself, until it was left as often.
    void takeAlt() { ++m_taking; }
    void leaveAlt() { --m_taking; }
    // Asks the keyboard, whatever was seen before.
    void look();

    bool eventFilter(QObject *receiver, QEvent *event) override;

signals:
    void changed();

private:
    explicit HeldKeys(QObject *parent);

    void note(const QKeyEvent &event);
    void forget();

    // By the place on the keyboard, because Alt is another key when Shift was pressed first or
    // comes meanwhile. Whether it was Alt.
    QHash<quint32, bool> m_down;
    // Held when the window got the keyboard; nobody knows which key it is.
    bool m_altBefore = false;
    bool m_superBefore = false;
    int m_taking = 0;
};

} // namespace wakaba
