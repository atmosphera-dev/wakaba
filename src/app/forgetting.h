// SPDX-FileCopyrightText: Copyright 2026 Alex Indigo
// SPDX-License-Identifier: GPL-3.0-or-later

#pragma once

#include <QObject>
#include <QPointer>
#include <QTimer>

class QQmlEngine;

namespace wakaba {

class OpenEntries;

// Leaves nothing in memory of a place that has ended, for whatever reason: its profile was
// locked, or Guest or a window was closed. Its pages are gone then, but QML keeps what it
// showed of them, their texts, titles and addresses, until it clears away by itself. That can
// take hours.
//
// Only what nobody holds goes. Whoever shows a place lets go of it while its entry is ending.
class Forgetting : public QObject
{
    Q_OBJECT

public:
    // Both must outlive this object.
    Forgetting(OpenEntries &entries, QQmlEngine &engine, QObject *parent = nullptr);

    // Happens by itself when entries end. It takes a few rounds of the event loop, and starts
    // over if more end meanwhile.
    void forget();

signals:
    // Nothing is left of what was let go before.
    void forgotten();

private:
    void goOn();

    QQmlEngine &m_engine;
    QTimer m_soon;
    // Something that only QML has and nobody uses. QML clears away in steps, and what was let go
    // after it began stays until the next time. When this has gone, it began late enough.
    QPointer<QObject> m_sign;
    int m_roundsLeft = 0;
};

} // namespace wakaba
