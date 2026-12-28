// SPDX-FileCopyrightText: Copyright 2026 Alex Indigo
// SPDX-License-Identifier: GPL-3.0-or-later

#include "wheelsteps.h"

#include "ScrollPhysics.h"

#include <QEasingCurve>
#include <QGuiApplication>
#include <QWheelEvent>

#include <algorithm>
#include <cmath>
#include <utility>

namespace wakaba {

using namespace Qt::StringLiterals;

namespace physics = InterActive::ScrollPhysics;

double wheelDistance(double angle)
{
    return -angle / wheel::stepAngle * wheel::stepDistance;
}

bool isWholeSteps(int angle)
{
    return angle != 0 && angle % wheel::stepAngle == 0;
}

bool isAcross(QPoint angle)
{
    return std::abs(angle.x()) > std::abs(angle.y());
}

WheelSteps::WheelSteps(QObject *parent) : QObject(parent)
{
    m_motion.setDuration(wheel::stepDuration);
    m_motion.setEasingCurve(QEasingCurve::OutCubic);
    connect(&m_motion, &QVariantAnimation::valueChanged, this, [this](const QVariant &value) {
        // It also tells its value when it only gets a new start or end.
        if (m_motion.state() == QAbstractAnimation::Running)
            write(value.toDouble());
    });
    connect(&m_motion, &QAbstractAnimation::finished, this, [this] { setMoving(false); });
}

void WheelSteps::setTarget(QQuickItem *target)
{
    if (m_target == target)
        return;
    stop();
    if (m_target) {
        m_target->removeEventFilter(this);
        m_target->disconnect(this);
    }
    m_target = target;
    if (target) {
        target->installEventFilter(this);
        // Both, because the direction may be set later.
        connect(target, SIGNAL(contentXChanged()), this, SLOT(checkPlace()));
        connect(target, SIGNAL(contentYChanged()), this, SLOT(checkPlace()));
    }
    emit targetChanged();
}

void WheelSteps::stop()
{
    m_motion.stop();
    setMoving(false);
}

bool WheelSteps::eventFilter(QObject *watched, QEvent *event)
{
    if (watched != m_target || event->type() != QEvent::Wheel
        || !m_target->property("interactive").toBool())
        return false;
    const auto &turned = *static_cast<QWheelEvent *>(event);
    // Fingers that go across would make lines drift that only go up and down.
    if (!m_sideways && turned.phase() == Qt::ScrollUpdate && isAcross(turned.angleDelta())) {
        event->ignore();
        return true;
    }
    const std::optional<Step> step = stepOf(turned);
    // What can't move here may move something around it.
    if (step)
        event->setAccepted(scrollBy(*step));
    if (!turned.angleDelta().isNull() || !turned.pixelDelta().isNull())
        emit used();
    return step.has_value();
}

// Nothing for what is left to others.
std::optional<WheelSteps::Step> WheelSteps::stepOf(const QWheelEvent &event) const
{
    const QPoint angle = event.angleDelta();
    const bool across = m_sideways && isAcross(angle);
    const int turned = across ? angle.x() : angle.y();
    if (event.phase() == Qt::NoScrollPhase) {
        if (turned == 0)
            return {};
        return Step{wheelDistance(turned), !isWholeSteps(turned)};
    }
    if (!m_sideways || event.phase() != Qt::ScrollUpdate)
        return {};
    const int pixels = across ? event.pixelDelta().x() : event.pixelDelta().y();
    const bool wayland = QGuiApplication::platformName().startsWith("wayland"_L1);
    return Step{-physics::normalizeWaylandWheelDelta(pixels, turned, wayland)
                        * physics::ScrollConstants::contactGain,
                true};
}

// Returns false when there is no way to go.
bool WheelSteps::scrollBy(const Step &step)
{
    const double from = place();
    const double pending = m_moving ? m_motion.endValue().toDouble() - from : 0;
    double goal = from + pending + step.distance;
    // Turning back counts from here and not from where it would have ended.
    if (pending * step.distance < 0)
        goal = from + step.distance;
    goal = withinBounds(goal);
    if (goal == from) {
        stop();
        return false;
    }
    m_motion.stop();
    if (step.atOnce) {
        setMoving(false);
        write(goal);
        return true;
    }
    m_motion.setStartValue(from);
    m_motion.setEndValue(goal);
    m_exact = from;
    m_written = std::round(from);
    setMoving(true);
    m_motion.start();
    return true;
}

void WheelSteps::write(double place)
{
    if (!m_target)
        return;
    // Whole pixels, so that everything that goes with the lines stays with them. What is left
    // counts for the next step, or the smallest ones would go nowhere.
    m_exact = withinBounds(place);
    m_written = std::round(m_exact);
    m_target->setProperty(placeName(), m_written);
}

// Whoever scrolls the target otherwise wins.
void WheelSteps::checkPlace()
{
    if (m_moving && !isOurs(m_target->property(placeName()).toDouble()))
        stop();
}

bool WheelSteps::isOurs(double place) const
{
    return std::abs(place - m_written) < 0.51 && std::abs(m_exact - m_written) < 0.51;
}

void WheelSteps::setMoving(bool moving)
{
    if (std::exchange(m_moving, moving) != moving)
        emit movingChanged();
}

double WheelSteps::place() const
{
    const double place = m_target ? m_target->property(placeName()).toDouble() : 0;
    return isOurs(place) ? m_exact : place;
}

double WheelSteps::withinBounds(double place) const
{
    const auto number = [this](const char *name) { return m_target->property(name).toDouble(); };
    const physics::ViewportExtents bounds = m_sideways
            ? physics::clampViewportExtents(number("originX"), number("contentWidth"),
                                            number("leftMargin"), number("rightMargin"),
                                            m_target->width())
            : physics::clampViewportExtents(number("originY"), number("contentHeight"),
                                            number("topMargin"), number("bottomMargin"),
                                            m_target->height());
    return std::clamp(place, bounds.minY, bounds.maxY);
}

} // namespace wakaba
