// SPDX-FileCopyrightText: Copyright 2026 Alex Indigo
// SPDX-License-Identifier: GPL-3.0-or-later

#pragma once

#include <QObject>
#include <QPointer>
#include <QQuickItem>
#include <QVariantAnimation>
#include <QtQmlIntegration/qqmlintegration.h>

#include <optional>

class QWheelEvent;

namespace wakaba {

// How a mouse wheel scrolls. To be tuned by hand. How a touchpad does is in ScrollConstants in
// src/thirdparty/interactive/ScrollPhysics.h.
namespace wheel {

// How far, in pixels, one step of the wheel goes.
constexpr double stepDistance = 48;
// How long that takes, in milliseconds. The next step can come before that.
constexpr int stepDuration = 135;
// What Qt calls one step.
constexpr int stepAngle = 120;

} // namespace wheel

// How far to scroll for this much turning of a wheel. Turning it away from the user, which is
// positive, scrolls back.
double wheelDistance(double angle);
// Whether the wheel went whole steps. A touchpad in an X server and fine wheels tell every
// little movement; these are followed at once.
bool isWholeSteps(int angle);
// Whether the movement goes rather sideways than up or down.
bool isAcross(QPoint angle);

// Scrolls a Flickable with the mouse wheel: the same distance for each step, however fast they
// come. Qt's own way makes that depend on the time between them.
//
// What a touchpad does in Wayland is left to IAScrollBehavior. That only knows the vertical
// direction, so a row that goes sideways follows the fingers here, without coasting.
class WheelSteps : public QObject
{
    Q_OBJECT
    QML_ELEMENT
    Q_PROPERTY(QQuickItem *target READ target WRITE setTarget NOTIFY targetChanged)
    // Whether the target is scrolled sideways, with a wheel in either direction.
    Q_PROPERTY(bool sideways MEMBER m_sideways NOTIFY sidewaysChanged)
    Q_PROPERTY(bool moving READ isMoving NOTIFY movingChanged)

public:
    explicit WheelSteps(QObject *parent = nullptr);

    QQuickItem *target() const { return m_target; }
    void setTarget(QQuickItem *target);
    bool isMoving() const { return m_moving; }

    // Stays where it is now.
    Q_INVOKABLE void stop();

signals:
    void targetChanged();
    void sidewaysChanged();
    void movingChanged();
    // The user turned the wheel or moved fingers on the touchpad here, whether something
    // could move or not.
    void used();

protected:
    bool eventFilter(QObject *watched, QEvent *event) override;

private slots:
    void checkPlace();

private:
    // What an event asks for: how far, and whether the target follows at once.
    struct Step
    {
        double distance = 0;
        bool atOnce = false;
    };

    std::optional<Step> stepOf(const QWheelEvent &event) const;
    bool scrollBy(const Step &step);
    void write(double place);
    void setMoving(bool moving);
    const char *placeName() const { return m_sideways ? "contentX" : "contentY"; }
    double place() const;
    bool isOurs(double place) const;
    double withinBounds(double place) const;

    QPointer<QQuickItem> m_target;
    bool m_sideways = false;
    bool m_moving = false;
    QVariantAnimation m_motion;
    // Where this last scrolled to, and the same in whole pixels. When the target is elsewhere,
    // someone else moved it.
    double m_exact = 0;
    double m_written = 0;
};

} // namespace wakaba
