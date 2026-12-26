// SPDX-License-Identifier: LGPL-3.0-or-later
#pragma once

#include "Appearance.h"
#include "ScrollPhysics.h"
#include <QPointer>
#include <QQmlParserStatus>
#include <QQuickItem>
#include <memory>

namespace InterActive {

class ScrollWindowCoordinator;

class ScrollOverscrollTransform final : public QQuickTransform
{
public:
    void applyTo(QMatrix4x4 *matrix) const override;
    void setOffset(qreal offset);

private:
    qreal m_offset = 0;
};

class ScrollBehavior : public QObject, public QQmlParserStatus
{
    Q_OBJECT
    Q_INTERFACES(QQmlParserStatus)
    QML_NAMED_ELEMENT(IAScrollBehavior)
    Q_PROPERTY(QQuickItem *target READ target WRITE setTarget NOTIFY targetChanged FINAL)
    Q_PROPERTY(QQuickItem *_scrollView READ scrollView WRITE setScrollView NOTIFY scrollViewChanged FINAL)
    Q_PROPERTY(InterActive::Appearance *source READ source WRITE setSource NOTIFY sourceChanged FINAL)
    Q_PROPERTY(bool enabled READ enabled WRITE setEnabled NOTIFY enabledChanged FINAL)
    Q_PROPERTY(bool overscrollEnabled READ overscrollEnabled WRITE setOverscrollEnabled NOTIFY overscrollEnabledChanged FINAL)
    Q_PROPERTY(qreal coastDecay READ coastDecay WRITE setCoastDecay RESET resetCoastDecay NOTIFY coastDecayChanged FINAL)
    Q_PROPERTY(qreal holdDecay READ holdDecay WRITE setHoldDecay RESET resetHoldDecay NOTIFY holdDecayChanged FINAL)
    Q_PROPERTY(bool active READ active NOTIFY activeChanged FINAL)
    Q_PROPERTY(QString phase READ phase NOTIFY phaseChanged FINAL)
    Q_PROPERTY(qreal overscrollOffset READ overscrollOffset NOTIFY overscrollOffsetChanged FINAL)
    Q_PROPERTY(QVariantList diagnostics READ diagnostics NOTIFY diagnosticsChanged FINAL)

public:
    explicit ScrollBehavior(QObject *parent = nullptr);
    ~ScrollBehavior() override;

    void classBegin() override;
    void componentComplete() override;
    QQuickItem *target() const { return m_target; }
    QQuickItem *scrollView() const { return m_scrollView; }
    Appearance *source() const { return m_source; }
    bool enabled() const { return m_enabled; }
    bool overscrollEnabled() const { return m_overscrollEnabled; }
    qreal coastDecay() const { return m_coastDecay; }
    qreal holdDecay() const { return m_holdDecay; }
    bool active() const { return m_phase != Phase::Idle; }
    QString phase() const;
    qreal overscrollOffset() const { return m_offset; }
    QVariantList diagnostics() const;

    void setTarget(QQuickItem *target);
    void setScrollView(QQuickItem *view);
    void setSource(Appearance *source);
    void setEnabled(bool enabled);
    void setOverscrollEnabled(bool enabled);
    void setCoastDecay(qreal value);
    void setHoldDecay(qreal value);
    void resetCoastDecay();
    void resetHoldDecay();
    Q_INVOKABLE void resetOverrides();

signals:
    void targetChanged();
    void scrollViewChanged();
    void sourceChanged();
    void enabledChanged();
    void overscrollEnabledChanged();
    void coastDecayChanged();
    void holdDecayChanged();
    void activeChanged();
    void phaseChanged();
    void overscrollOffsetChanged();
    void diagnosticsChanged();
    void movementStarted();
    void movementEnded();

protected:
    bool eventFilter(QObject *watched, QEvent *event) override;

private slots:
    void positionChanged();
    void eligibilityChanged();

private:
    friend class ScrollWindowCoordinator;

    enum class Phase { Idle, Contact, Coast, HoldDecay, Bounce };
    struct ViewportProperties;
    struct DecayOverride {
        std::optional<qreal> value;
        QVariantList diagnostics;
    };

    void updateRegistration();
    void detach();
    void setRegistered(bool registered);
    void setDuplicate(bool duplicate);
    void observeProperty(QObject *object, const QMetaProperty &property, const char *slot);
    Appearance *defaultSource() const;
    void setDecayOverride(DecayOverride &override, const QString &token, const QString &path, qreal value);
    void clearOverrides(DecayOverride *first, DecayOverride *second = nullptr);
    void updateDecay();
    void updateOverscrollEligibility();
    bool eligible() const;
    ScrollPhysics::ViewportExtents extents() const;
    bool canMove(double delta) const;
    bool canOverscroll() const;
    double position() const;
    void writePosition(double requested);

    void startContact(double beginTime);
    void applyContact(double delta, double time);
    void finishContact(double time, double now);
    void advance(double now);
    void startBounce(double now);
    void rebaseHold();
    void setPhase(Phase phase);
    void setOverscroll(double position);
    void cancel();

    QPointer<QQuickItem> m_target;
    QPointer<QQuickItem> m_scrollView;
    QPointer<Appearance> m_source;
    QPointer<ScrollWindowCoordinator> m_coordinator;
    std::unique_ptr<ViewportProperties> m_properties;
    std::unique_ptr<ScrollOverscrollTransform> m_transform;
    DecayOverride m_coastOverride;
    DecayOverride m_holdOverride;
    qreal m_coastDecay = 3;
    qreal m_holdDecay = 30;
    qreal m_offset = 0;
    bool m_complete = true;
    bool m_enabled = true;
    bool m_overscrollEnabled = true;
    bool m_duplicate = false;
    bool m_writing = false;

    Phase m_phase = Phase::Idle;
    ScrollPhysics::TouchEpisode m_touch;
    ScrollPhysics::VelocityTracker m_samples;
    ScrollPhysics::HoldDecayState m_hold{};
    ScrollPhysics::OverscrollSpring m_spring{};
    double m_model = 0;
    double m_lastWritten = 0;
    double m_lastInput = 0;
    double m_contactDirection = 0;
    double m_velocity = 0;
    double m_bankedVelocity = 0;
    double m_overscroll = 0;
    double m_lastFrame = 0;
};

} // namespace InterActive
