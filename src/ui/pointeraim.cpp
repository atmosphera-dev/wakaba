// SPDX-FileCopyrightText: Copyright 2026 Alex Indigo
// SPDX-License-Identifier: GPL-3.0-or-later

#include "pointeraim.h"

#include <QLineF>

#include <algorithm>
#include <cmath>
#include <utility>

namespace wakaba {

namespace {

std::chrono::milliseconds currentTime()
{
    using namespace std::chrono;
    return duration_cast<milliseconds>(steady_clock::now().time_since_epoch());
}

// From -180 to 180 degrees.
double turn(double from, double to)
{
    return std::remainder(to - from, 360);
}

} // namespace

bool isHeadingFor(const QList<PointerStep> &steps, const QRectF &target,
                  std::chrono::milliseconds now)
{
    if (steps.size() < 2 || target.isEmpty() || now - steps.last().time >= aim::restAfter)
        return false;

    const QPointF pointer = steps.last().place;
    // Arrived. The edges belong to the target.
    if (target.contains(pointer))
        return true;
    // The last place before the time that counts, or the first one there is.
    const auto recent = std::find_if(steps.cbegin(), steps.cend(), [&](const PointerStep &step) {
        return steps.last().time - step.time < aim::directionOver;
    });
    const QPointF from = (recent == steps.cbegin() ? recent : std::prev(recent))->place;
    const QLineF way(from, pointer);
    if (way.length() < aim::shortestWay)
        return false;

    const bool beside = pointer.x() < target.left();
    const bool above = pointer.y() < target.top();
    // From beside and above, the straight way in can also lead through the upper side.
    const QPointF one = beside && above
            ? target.topLeft() + QPointF(target.width() * aim::upperSide, 0)
            : target.topLeft();
    const QPointF other = beside || !above ? target.bottomLeft() : target.topRight();
    const double first = QLineF(pointer, one).angle();
    const double opening = turn(first, QLineF(pointer, other).angle());
    // Positive on the side of the other corner.
    const double direction = turn(first, way.angle()) * (opening < 0 ? -1 : 1);
    return direction >= -aim::widening && direction <= std::abs(opening) + aim::widening;
}

PointerAim::PointerAim(QObject *parent) : QObject(parent)
{
    m_rest.setSingleShot(true);
    connect(&m_rest, &QTimer::timeout, this, &PointerAim::rest);
}

void PointerAim::moveTo(QPointF place)
{
    if (!m_steps.isEmpty() && m_steps.last().place == place)
        return;
    const auto now = currentTime();
    // One older step is kept: where the pointer was before it began to move.
    while (m_steps.size() > 1 && now - m_steps.at(1).time >= aim::directionOver)
        m_steps.removeFirst();
    m_steps.append({place, now});
    m_catchingUp = false;
    waitForRest(aim::restAfter - aim::catchUp);
    update();
}

void PointerAim::waitForRest(std::chrono::milliseconds time)
{
    m_restEnd = currentTime() + time;
    m_rest.start(time);
}

void PointerAim::rest()
{
    const auto now = currentTime();
    const bool isLate = now - m_restEnd > aim::catchUp;
    const bool mayWait = now - m_steps.last().time < aim::restAtLast;
    if ((!m_catchingUp || isLate) && mayWait) {
        m_catchingUp = true;
        waitForRest(aim::catchUp);
    } else {
        update();
    }
}

void PointerAim::update()
{
    // The timer may be a moment early; when it ends, the pointer rests.
    const bool aiming = m_rest.isActive() && isHeadingFor(m_steps, m_target, currentTime());
    if (std::exchange(m_aiming, aiming) != aiming)
        emit aimingChanged();
}

} // namespace wakaba
