// SPDX-FileCopyrightText: Copyright 2026 Alex Indigo
// SPDX-License-Identifier: GPL-3.0-or-later

#pragma once

#include "pointing.h"

#include <QHoverEvent>
#include <QList>
#include <QObject>
#include <QPointF>
#include <QPointer>
#include <QQuickItem>
#include <QRectF>
#include <QTimer>
#include <QtQmlIntegration/qqmlintegration.h>

#include <chrono>
#include <memory>
#include <optional>

namespace wakaba {

// Where the pointer was, and when.
struct PointerStep
{
    QPointF place;
    std::chrono::milliseconds time;
};

// What a pointer can be on its way to, in the same coordinates as the pointer. What isn't
// there is empty.
struct PointerPlaces
{
    // The outline of the element on the page, and its lit lines in the source.
    QRectF element;
    QRectF source;
    // How far the outline reaches past the element.
    double gap = 0;
    // The line between them; see JoiningLine.
    QPointF lineStart;
    QPointF lineEnd;
    // The CSS part.
    QRectF styles;
};

enum class PointerSide { Page, Source };

enum class PointerWay {
    // It means what is under it.
    None,
    // It moves toward something.
    Heading,
    // It is between the element and its source, or has arrived there.
    Corridor,
    // It has come a good part of the way to the CSS part.
    ToStyles,
};

// Whether a pointer moves into the angle in which it sees the sides of the target that face
// it, or is there already. steps are the last places, the newest at the end. widening is how
// many degrees beside that angle still count.
bool isHeadingFor(const QList<PointerStep> &steps, const QRectF &target,
                  std::chrono::milliseconds now, double widening);

// How much of the way to the CSS part a pointer has behind it, from 0 to 1. It came from the
// element, or from its lines in the source.
double partOfWayToStyles(QPointF place, const PointerPlaces &places, PointerSide from);

// The place on the line, from 0 at its start to 1 at its end. As JoiningLine draws it.
QPointF pointOnLine(QPointF start, QPointF end, double part);

// Whether a place is near enough to the line between the element and its source.
bool isInCorridor(QPointF place, const PointerPlaces &places);

// Whether a pointer is on its way, and must not change what is highlighted. from is the side
// where it last meant something. How long it may rest on the way depends on the way.
PointerWay pointerWay(const QList<PointerStep> &steps, const PointerPlaces &places,
                      PointerSide from, std::chrono::milliseconds now);
std::chrono::milliseconds restOn(PointerWay way);
std::chrono::milliseconds remainingRest(PointerWay way, std::chrono::milliseconds lastMovement,
                                        std::chrono::milliseconds now);

// Follows the pointer and says whether it is on its way between the pointed element, its
// source and the CSS part. Whatever it crosses until then is not meant.
class PointerAim : public QObject
{
    Q_OBJECT
    QML_ELEMENT
    // See PointerPlaces.
    Q_PROPERTY(QRectF element READ element WRITE setElement NOTIFY placesChanged)
    Q_PROPERTY(double gap READ gap WRITE setGap NOTIFY placesChanged)
    Q_PROPERTY(QRectF source READ source WRITE setSource NOTIFY placesChanged)
    Q_PROPERTY(QPointF lineStart READ lineStart WRITE setLineStart NOTIFY placesChanged)
    Q_PROPERTY(QPointF lineEnd READ lineEnd WRITE setLineEnd NOTIFY placesChanged)
    Q_PROPERTY(QRectF styles READ styles WRITE setStyles NOTIFY placesChanged)
    Q_PROPERTY(bool aiming READ isAiming NOTIFY aimingChanged)

public:
    explicit PointerAim(QObject *parent = nullptr);

    QRectF element() const { return m_places.element; }
    void setElement(const QRectF &element);
    double gap() const { return m_places.gap; }
    void setGap(double gap);
    QRectF source() const { return m_places.source; }
    void setSource(const QRectF &source);
    QPointF lineStart() const { return m_places.lineStart; }
    void setLineStart(QPointF start);
    QPointF lineEnd() const { return m_places.lineEnd; }
    void setLineEnd(QPointF end);
    QRectF styles() const { return m_places.styles; }
    void setStyles(const QRectF &styles);

    bool isAiming() const { return m_aiming; }

    // aiming is up to date when these return. The same place again changes nothing.
    Q_INVOKABLE void moveOnPage(QPointF place) { moveTo(place, PointerSide::Page); }
    Q_INVOKABLE void moveOnSource(QPointF place) { moveTo(place, PointerSide::Source); }
    Q_INVOKABLE void reset();

    // While aimingChanged() is told because the pointer rests: for how many milliseconds it
    // has. Otherwise 0.
    Q_INVOKABLE int rested() const { return int(m_rested.count()); }

signals:
    void placesChanged();
    void aimingChanged();

private:
    template <typename Value>
    void setPlace(Value &place, const Value &value);
    void moveTo(QPointF place, PointerSide side);
    PointerWay wayNow(std::chrono::milliseconds now);
    void waitForRest(std::chrono::milliseconds time);
    void rest();
    void reconsider();
    void setWay(PointerWay way);

    PointerPlaces m_places;
    QList<PointerStep> m_steps;
    // Where the pointer is, and where it last meant something.
    PointerSide m_side = PointerSide::Page;
    PointerSide m_from = PointerSide::Page;
    QTimer m_rest;
    // Where the pointer was last on its way to the CSS part, and moving.
    std::optional<PointerStep> m_toStyles;
    bool m_catchingUp = false;
    // When m_rest should end.
    std::chrono::milliseconds m_restEnd{0};
    bool m_aiming = false;
    std::chrono::milliseconds m_rested{0};
};

// Qt switches entries as soon as they receive hover. Delay that event while the
// pointer crosses siblings on its way to the open submenu. A press still chooses immediately.
class MenuAim : public QObject
{
    Q_OBJECT
    QML_ELEMENT
    Q_PROPERTY(QQuickItem *target READ target WRITE setTarget NOTIFY targetChanged)

public:
    explicit MenuAim(QObject *parent = nullptr);
    QQuickItem *target() const { return m_target; }
    void setTarget(QQuickItem *target);
    Q_INVOKABLE void watch(QQuickItem *entry);
    Q_INVOKABLE void reset();

signals:
    void targetChanged();

private:
    bool eventFilter(QObject *entry, QEvent *event) override;
    void cancel();
    void settle();

    QPointer<QQuickItem> m_target;
    QPointer<QWindow> m_window;
    QList<PointerStep> m_steps;
    QPointer<QObject> m_crossed;
    std::unique_ptr<QHoverEvent> m_hover;
    QTimer m_rest;
};

// Lets an element be pointed at only once the pointer has stayed on it for a moment, so that
// crossing the lines of the source doesn't flicker.
class SettlingNode : public QObject
{
    Q_OBJECT
    QML_ELEMENT
    // How long that moment is, in milliseconds.
    Q_PROPERTY(int time READ time CONSTANT)

public:
    explicit SettlingNode(QObject *parent = nullptr);

    int time() const { return int(pointing::settleAfter.count()); }

    // The pointer is on this element now, and has rested there for so many milliseconds.
    Q_INVOKABLE void offer(int nodeId, int rested = 0);
    // This one counts at once.
    Q_INVOKABLE void choose(int nodeId);
    // The pointer means nothing here any more.
    Q_INVOKABLE void cancel();

signals:
    void settled(int nodeId);

private:
    QTimer m_wait;
    int m_nodeId = 0;
};

} // namespace wakaba
