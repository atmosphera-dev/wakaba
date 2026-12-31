// SPDX-FileCopyrightText: Copyright 2026 Alex Indigo
// SPDX-License-Identifier: GPL-3.0-or-later

#include "pointeraim.h"

#include <QCoreApplication>
#include <QLineF>
#include <QQuickWindow>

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

// Keep one older step: where the pointer was before it began to move.
void remember(QList<PointerStep> &steps, QPointF place, std::chrono::milliseconds now)
{
    while (steps.size() > 1 && now - steps.at(1).time >= pointing::remembered)
        steps.removeFirst();
    steps.append({place, now});
}

// From -180 to 180 degrees.
double turn(double from, double to)
{
    return std::remainder(to - from, 360);
}

// Everything as in a mirror, so that a target always lies to the right of the pointer or
// below it.
QPointF mirrored(QPointF place, bool sideways, bool upright)
{
    return {sideways ? -place.x() : place.x(), upright ? -place.y() : place.y()};
}

QRectF mirrored(const QRectF &box, bool sideways, bool upright)
{
    return QRectF(mirrored(box.topLeft(), sideways, upright),
                  mirrored(box.bottomRight(), sideways, upright))
            .normalized();
}

// The edges belong to the box.
bool isIn(const QRectF &box, QPointF place)
{
    return !box.isEmpty() && box.contains(place);
}

// Where the movement began that tells the direction: the last place before the time that
// counts, or the first one there is. Further back when the pointer is slow, or when the
// program was busy and hears of a single small step.
QPointF startOfDirection(const QList<PointerStep> &steps)
{
    const PointerStep &last = steps.last();
    for (auto step = steps.crbegin(); step != steps.crend(); ++step) {
        if (last.time - step->time >= pointing::directionOver
            && QLineF(step->place, last.place).length() >= pointing::shortestWay) {
            return step->place;
        }
    }
    return steps.first().place;
}

} // namespace

bool isHeadingFor(const QList<PointerStep> &steps, const QRectF &box, std::chrono::milliseconds now,
                  double widening)
{
    if (steps.size() < 2 || box.isEmpty() || now - steps.last().time >= pointing::restAfter)
        return false;
    // Arrived.
    if (isIn(box, steps.last().place))
        return true;

    const bool sideways = steps.last().place.x() > box.right();
    const bool upright = steps.last().place.y() > box.bottom();
    const QRectF target = mirrored(box, sideways, upright);
    const QPointF pointer = mirrored(steps.last().place, sideways, upright);
    const QLineF way(mirrored(startOfDirection(steps), sideways, upright), pointer);
    if (way.length() < pointing::shortestWay)
        return false;

    const bool beside = pointer.x() < target.left();
    const bool above = pointer.y() < target.top();
    // From beside and above, the straight way in can also lead through the upper side.
    const QPointF one = beside && above
            ? target.topLeft() + QPointF(target.width() * pointing::upperSide, 0)
            : target.topLeft();
    const QPointF other = beside || !above ? target.bottomLeft() : target.topRight();
    const double first = QLineF(pointer, one).angle();
    const double opening = turn(first, QLineF(pointer, other).angle());
    // Positive on the side of the other corner.
    const double direction = turn(first, way.angle()) * (opening < 0 ? -1 : 1);
    return direction >= -widening && direction <= std::abs(opening) + widening;
}

QPointF pointOnLine(QPointF start, QPointF end, double part)
{
    // Both control points are halfway between the ends, each at the height of its end. So
    // the line goes up or down as smoothstep() does.
    const double rest = 1 - part;
    const double middle = (start.x() + end.x()) / 2;
    return {rest * rest * rest * start.x() + 3 * rest * part * middle
                    + part * part * part * end.x(),
            start.y() + (end.y() - start.y()) * part * part * (3 - 2 * part)};
}

bool isInCorridor(QPointF place, const PointerPlaces &places)
{
    if (places.element.isEmpty() || places.source.isEmpty())
        return false;
    const double narrow = pointing::corridorAtElement;
    // Close enough to each other that their circles leave no gaps.
    constexpr int parts = 48;
    // The last one that isn't further to the right than the place.
    double before = 0;
    for (int i = 0; i <= parts; ++i) {
        const double part = double(i) / parts;
        const QPointF onLine = pointOnLine(places.lineStart, places.lineEnd, part);
        if (QLineF(onLine, place).length() <= narrow)
            return true;
        if (onLine.x() <= place.x())
            before = part;
    }
    // It gets wider up and down, and only between its ends: what is beside the element has
    // nothing to do with many lines in the source.
    if (place.x() < places.lineStart.x() || place.x() > places.lineEnd.x())
        return false;
    const double wide = std::max(narrow, places.source.height() / 2 + pointing::corridorPastSource);
    const double middle = pointOnLine(places.lineStart, places.lineEnd, before).y();
    return std::abs(place.y() - middle) <= narrow + (wide - narrow) * before;
}

// The way between the element and its source.
static PointerWay wayAcross(const QList<PointerStep> &steps, const PointerPlaces &places,
                            PointerSide from, std::chrono::milliseconds now)
{
    if (places.element.isEmpty() || places.source.isEmpty())
        return PointerWay::None;
    const QPointF pointer = steps.last().place;
    // What is between an element and its outline is already something else on the page, but
    // nobody means that.
    const double gap = places.gap;
    const QRectF start = from == PointerSide::Page ? places.element.adjusted(gap, gap, -gap, -gap)
                                                   : places.source;
    const QRectF &goal = from == PointerSide::Page ? places.source : places.element;
    const auto isHeading = [&](const QRectF &target) {
        return isHeadingFor(steps, target, now, pointing::wideningAcross);
    };
    // What is inside the element where it starts can be pointed at like anything else, unless
    // the pointer sets out from there.
    if (isIn(start, pointer))
        return isHeading(goal) ? PointerWay::Heading : PointerWay::None;
    if (isIn(places.element, pointer) || isIn(goal, pointer) || isInCorridor(pointer, places)) {
        return now - steps.last().time < pointing::corridorRest ? PointerWay::Corridor
                                                                : PointerWay::None;
    }
    // It may also turn around on the way.
    return isHeading(goal) || isHeading(start) ? PointerWay::Heading : PointerWay::None;
}

static double distance(const QRectF &box, QPointF place)
{
    const double x = std::max({box.left() - place.x(), 0.0, place.x() - box.right()});
    const double y = std::max({box.top() - place.y(), 0.0, place.y() - box.bottom()});
    return std::hypot(x, y);
}

double partOfWayToStyles(QPointF place, const PointerPlaces &places, PointerSide from)
{
    const QRectF &start = from == PointerSide::Page ? places.element : places.source;
    if (start.isEmpty() || places.styles.isEmpty())
        return 0;
    const double behind = distance(start, place);
    const double ahead = distance(places.styles, place);
    return behind + ahead > 0 ? behind / (behind + ahead) : 0;
}

PointerWay pointerWay(const QList<PointerStep> &steps, const PointerPlaces &places,
                      PointerSide from, std::chrono::milliseconds now)
{
    if (steps.isEmpty())
        return PointerWay::None;
    const auto isToStyles = [&](std::chrono::milliseconds when) {
        return isHeadingFor(steps, places.styles, when, pointing::widening);
    };
    const PointerStep &last = steps.last();
    if (now - last.time < pointing::stylesRest && isToStyles(last.time)
        && partOfWayToStyles(last.place, places, from) >= pointing::partToStyles) {
        return PointerWay::ToStyles;
    }
    const PointerWay across = wayAcross(steps, places, from, now);
    return across == PointerWay::None && isToStyles(now) ? PointerWay::Heading : across;
}

std::chrono::milliseconds restOn(PointerWay way)
{
    switch (way) {
    case PointerWay::Corridor:
        return pointing::corridorRest;
    case PointerWay::ToStyles:
        return pointing::stylesRest;
    case PointerWay::None:
    case PointerWay::Heading:
        break;
    }
    return pointing::restAfter;
}

PointerAim::PointerAim(QObject *parent) : QObject(parent)
{
    m_rest.setSingleShot(true);
    connect(&m_rest, &QTimer::timeout, this, &PointerAim::rest);
    connect(this, &PointerAim::placesChanged, this, &PointerAim::reconsider);
}

std::chrono::milliseconds remainingRest(PointerWay way, std::chrono::milliseconds lastMovement,
                                        std::chrono::milliseconds now)
{
    return std::max(std::chrono::milliseconds::zero(),
                    lastMovement + restOn(way) - pointing::catchUp - now);
}

// The way of the last movement. A hand that rests on the way to the CSS part shakes a little,
// which has no direction, and is no reason to end the rest.
PointerWay PointerAim::wayNow(std::chrono::milliseconds now)
{
    const PointerWay way = pointerWay(m_steps, m_places, m_from, now);
    if (way == PointerWay::ToStyles) {
        m_toStyles = m_steps.last();
        return way;
    }
    const bool isShaking = m_toStyles && now - m_toStyles->time < pointing::stylesRest
            && QLineF(m_toStyles->place, m_steps.last().place).length() < pointing::restingHand;
    if (isShaking)
        return PointerWay::ToStyles;
    m_toStyles.reset();
    return way;
}

void PointerAim::reconsider()
{
    if (m_steps.isEmpty())
        return;
    const PointerWay way = wayNow(currentTime());
    if (way == PointerWay::None)
        m_rest.stop();
    else if (!m_rest.isActive())
        waitForRest(remainingRest(way, m_steps.last().time, currentTime()));
    setWay(way);
}

template <typename Value>
void PointerAim::setPlace(Value &place, const Value &value)
{
    if (std::exchange(place, value) != value)
        emit placesChanged();
}

void PointerAim::setElement(const QRectF &element)
{
    setPlace(m_places.element, element);
}

void PointerAim::setGap(double gap)
{
    setPlace(m_places.gap, gap);
}

void PointerAim::setSource(const QRectF &source)
{
    setPlace(m_places.source, source);
}

void PointerAim::setLineStart(QPointF start)
{
    setPlace(m_places.lineStart, start);
}

void PointerAim::setLineEnd(QPointF end)
{
    setPlace(m_places.lineEnd, end);
}

void PointerAim::setStyles(const QRectF &styles)
{
    setPlace(m_places.styles, styles);
}

void PointerAim::reset()
{
    m_rest.stop();
    m_steps.clear();
    m_side = PointerSide::Page;
    m_from = PointerSide::Page;
    m_toStyles.reset();
    m_catchingUp = false;
    m_rested = {};
    setWay(PointerWay::None);
}

void PointerAim::moveTo(QPointF place, PointerSide side)
{
    if (!m_steps.isEmpty() && m_steps.last().place == place)
        return;
    const auto now = currentTime();
    remember(m_steps, place, now);
    m_side = side;
    m_catchingUp = false;
    const PointerWay way = wayNow(now);
    const auto lastMovement = way == PointerWay::ToStyles ? m_toStyles->time : m_steps.last().time;
    if (way == PointerWay::None)
        m_rest.stop();
    else
        waitForRest(remainingRest(way, lastMovement, now));
    setWay(way);
}

void PointerAim::waitForRest(std::chrono::milliseconds time)
{
    m_restEnd = currentTime() + time;
    m_rest.start(time);
}

void PointerAim::rest()
{
    const auto now = currentTime();
    const bool isLate = now - m_restEnd > pointing::catchUp;
    const bool mayWait = now - m_steps.last().time < pointing::restAtLast;
    if ((!m_catchingUp || isLate) && mayWait) {
        m_catchingUp = true;
        waitForRest(pointing::catchUp);
        return;
    }
    m_toStyles.reset();
    m_rested = now - m_steps.last().time;
    setWay(PointerWay::None);
    m_rested = {};
}

void PointerAim::setWay(PointerWay way)
{
    // From here on, whatever is under the pointer is meant.
    if (way == PointerWay::None)
        m_from = m_side;
    const bool aiming = way != PointerWay::None;
    if (std::exchange(m_aiming, aiming) != aiming)
        emit aimingChanged();
}

MenuAim::MenuAim(QObject *parent) : QObject(parent)
{
    m_rest.setSingleShot(true);
    connect(&m_rest, &QTimer::timeout, this, &MenuAim::settle);
}

void MenuAim::watch(QQuickItem *entry)
{
    if (entry)
        entry->installEventFilter(this);
}

void MenuAim::setTarget(QQuickItem *target)
{
    if (m_target == target)
        return;
    cancel();
    if (m_window)
        m_window->removeEventFilter(this);
    m_target = target;
    m_window = target ? target->window() : nullptr;
    if (m_window)
        m_window->installEventFilter(this);
    emit targetChanged();
}

void MenuAim::cancel()
{
    m_rest.stop();
    m_crossed.clear();
    m_hover.reset();
}

void MenuAim::reset()
{
    cancel();
    m_steps.clear();
}

bool MenuAim::eventFilter(QObject *entry, QEvent *event)
{
    // Moving to a different popup can skip HoverLeave. Only settle a hover
    // if the pointer is still where that event put it.
    if (entry == m_window) {
        if (event->type() == QEvent::MouseMove && m_crossed
            && static_cast<QMouseEvent *>(event)->scenePosition() != m_steps.last().place)
            cancel();
        if (event->type() == QEvent::Leave || event->type() == QEvent::KeyPress)
            reset();
        return false;
    }
    if (event->type() == QEvent::MouseButtonPress) {
        reset();
        remember(m_steps, static_cast<QMouseEvent *>(event)->scenePosition(), currentTime());
    }
    if (event->type() == QEvent::HoverLeave && entry == m_crossed)
        cancel();
    if (event->type() != QEvent::HoverEnter && event->type() != QEvent::HoverMove)
        return false;

    const auto *hover = static_cast<QHoverEvent *>(event);
    const auto place = hover->scenePosition();
    if (!m_steps.isEmpty() && place == m_steps.last().place)
        return entry == m_crossed;
    const auto now = currentTime();
    remember(m_steps, place, now);
    if (!m_target
        || !isHeadingFor(m_steps, m_target->mapRectToScene(m_target->boundingRect()), now,
                         pointing::widening)) {
        cancel();
        return false;
    }
    m_crossed = entry;
    m_hover.reset(hover->clone());
    m_rest.start(pointing::settleAfter);
    return true;
}

void MenuAim::settle()
{
    // Let Qt handle the last hover normally, including focus and any next submenu.
    const auto hover = std::move(m_hover);
    const auto entry = m_crossed;
    m_crossed.clear();
    if (entry && m_target)
        QCoreApplication::sendEvent(entry, hover.get());
}

SettlingNode::SettlingNode(QObject *parent) : QObject(parent)
{
    m_wait.setSingleShot(true);
    connect(&m_wait, &QTimer::timeout, this, [this] { emit settled(m_nodeId); });
}

void SettlingNode::offer(int nodeId, int rested)
{
    // Moving on the same element is staying there.
    if (m_wait.isActive() && nodeId == m_nodeId)
        return;
    if (rested >= time()) {
        choose(nodeId);
        return;
    }
    m_nodeId = nodeId;
    m_wait.start(time() - rested);
}

void SettlingNode::choose(int nodeId)
{
    m_wait.stop();
    emit settled(nodeId);
}

void SettlingNode::cancel()
{
    m_wait.stop();
}

} // namespace wakaba
