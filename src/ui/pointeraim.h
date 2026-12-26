// SPDX-FileCopyrightText: Copyright 2026 Alex Indigo
// SPDX-License-Identifier: GPL-3.0-or-later

#pragma once

#include <QList>
#include <QObject>
#include <QPointF>
#include <QRectF>
#include <QTimer>
#include <QtQmlIntegration/qqmlintegration.h>

#include <chrono>

namespace wakaba {

// Where the pointer was, and when.
struct PointerStep
{
    QPointF place;
    std::chrono::milliseconds time;
};

// How the aim is judged. To be tuned by hand.
namespace aim {

// A pointer that did not move for this long rests.
constexpr std::chrono::milliseconds restAfter{150};
// The last part of that time is for movements that are already waiting because the program
// was busy. While even this part ends that much too late, they get it again.
constexpr std::chrono::milliseconds catchUp{50};
// But a pointer that did not move for this long rests in any case.
constexpr std::chrono::milliseconds restAtLast{1000};
// The direction is taken over this time, so that a shaking hand doesn't matter.
constexpr std::chrono::milliseconds directionOver{80};
// A shorter way than this, in pixels, has no direction yet.
constexpr double shortestWay = 3;
// How many degrees beside the target still count.
constexpr double widening = 8;
// How much of the upper side counts for a pointer that comes from the page: the part
// where the numbers and buttons are.
constexpr double upperSide = 0.5;

} // namespace aim

// Whether a pointer is on its way to the target: it moves into the angle in which
// it sees the sides of the target that face it. Those are the left side, and the
// upper side for a pointer above the target. steps are the last places, the
// newest at the end.
bool isHeadingFor(const QList<PointerStep> &steps, const QRectF &target,
                  std::chrono::milliseconds now);

// Follows the pointer and says whether it is on its way to the target. Whatever
// it crosses until then is not meant.
class PointerAim : public QObject
{
    Q_OBJECT
    QML_ELEMENT
    // In the same coordinates as the pointer. Without one there is no aim.
    Q_PROPERTY(QRectF target MEMBER m_target NOTIFY targetChanged)
    Q_PROPERTY(bool aiming READ isAiming NOTIFY aimingChanged)

public:
    explicit PointerAim(QObject *parent = nullptr);

    bool isAiming() const { return m_aiming; }

    // aiming is up to date when this returns. The same place again changes nothing.
    Q_INVOKABLE void moveTo(QPointF place);

signals:
    void targetChanged();
    void aimingChanged();

private:
    void waitForRest(std::chrono::milliseconds time);
    void rest();
    void update();

    QRectF m_target;
    QList<PointerStep> m_steps;
    QTimer m_rest;
    bool m_catchingUp = false;
    // When m_rest should end.
    std::chrono::milliseconds m_restEnd{0};
    bool m_aiming = false;
};

} // namespace wakaba
