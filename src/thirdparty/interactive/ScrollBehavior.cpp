// SPDX-License-Identifier: LGPL-3.0-or-later
#include "ScrollBehavior.h"
#include "WaylandHoldAdapter.h"

#include <QGuiApplication>
#include <QHash>
#include <QMatrix4x4>
#include <QMetaProperty>
#include <QQmlEngine>
#include <QQuickWindow>
#include <QScopedValueRollback>
#include <QWheelEvent>
#include <algorithm>
#include <chrono>
#include <cmath>
#include <limits>
#include <utility>

namespace InterActive {
namespace {

using namespace ScrollPhysics;

double monotonicMs()
{
    using namespace std::chrono;
    return duration<double, std::milli>(steady_clock::now().time_since_epoch()).count();
}

double holdTime(quint32 wireTime)
{
    // Wayland supplies the low 32 bits of CLOCK_MONOTONIC in milliseconds.
    // Unwrap around receipt, keeping the wire timestamp even when Qt batches.
    constexpr double wrap = 4294967296.0;
    const double now = std::floor(monotonicMs());
    return now + std::remainder(double(wireTime) - std::fmod(now, wrap), wrap);
}

bool supportsTrackpadScrolling()
{
    return QGuiApplication::platformName().startsWith(QStringLiteral("wayland"))
        || qEnvironmentVariable("IA_SCROLL_FORCE_ENABLE") == QStringLiteral("1");
}

QPointF preciseWheelDelta(const QWheelEvent &event)
{
    return {normalizeWaylandWheelDelta(event.pixelDelta().x(), event.angleDelta().x(), true),
            normalizeWaylandWheelDelta(event.pixelDelta().y(), event.angleDelta().y(), true)};
}

QMetaProperty propertyOf(const QMetaObject *type, const char *name)
{
    return type->property(type->indexOfProperty(name));
}

int enumValue(const QMetaProperty &property, const char *name, int fallback)
{
    bool ok = false;
    const int value = property.enumerator().keyToValue(name, &ok);
    return ok ? value : fallback;
}

// Qt visits this empty item only after all other paint-order targets and their
// pointer handlers have declined. A deferred fallback could not tell whether
// a native ancestor accepted the event after our item filter returned.
class WheelFallbackItem final : public QQuickItem
{
public:
    explicit WheelFallbackItem(QQuickItem *root) : QQuickItem(root)
    {
        setZ(std::numeric_limits<qreal>::lowest());
        setWidth(root->width());
        setHeight(root->height());
        connect(root, &QQuickItem::widthChanged, this, [this, root] { setWidth(root->width()); });
        connect(root, &QQuickItem::heightChanged, this, [this, root] { setHeight(root->height()); });
    }
};

} // namespace

class ScrollHoldRouter;

class ScrollWindowCoordinator final : public QObject
{
public:
    ScrollWindowCoordinator(QQuickWindow *window, ScrollHoldRouter *router);

    void add(ScrollBehavior *behavior);
    void remove(ScrollBehavior *behavior);
    void forgetMotion(ScrollBehavior *behavior);
    bool itemWheel(ScrollBehavior *behavior, QWheelEvent *event);
    bool scrollViewWheel(ScrollBehavior *behavior, QWheelEvent *event) const;
    void requestFrame();
    ScrollBehavior *holdOwner() const;
    quint64 holdGeneration() const { return m_motionGeneration; }
    double activityTime() const { return m_activityTime; }
    void holdBegin(quint32 time);
    void holdEnd(quint32 time, bool cancelled);

protected:
    bool eventFilter(QObject *watched, QEvent *event) override;

private:
    enum class Route { Pending, Passthrough, Owned };
    struct Sequence {
        quint64 generation;
        double beginTime;
        Route route = Route::Pending;
        bool firstUpdateSeen = false;
    };

    void promote(QQuickItem *target);
    void cancelInput();
    bool animating() const;
    bool windowWheel(QWheelEvent *event);
    bool fallbackWheel(QWheelEvent *event);
    bool latch(ScrollBehavior *behavior, QWheelEvent *event, Sequence &sequence, double delta);
    void advanceFrame();

    QQuickWindow *const m_window;
    ScrollHoldRouter *const m_router;
    QPointer<WheelFallbackItem> m_fallback;
    QList<ScrollBehavior *> m_behaviors;
    QHash<const QPointingDevice *, Sequence> m_sequences;
    QPointer<ScrollBehavior> m_motion;
    QPointer<ScrollBehavior> m_boundCandidate;
    const QWheelEvent *m_candidateEvent = nullptr;
    const QPointingDevice *m_motionDevice = nullptr;
    quint64 m_motionGeneration = 0;
    quint64 m_nextGeneration = 0;
    double m_activityTime = 0;
    bool m_frameQueued = false;
};

class ScrollHoldRouter final : public QObject
{
public:
    static ScrollHoldRouter *instance()
    {
        static QPointer<ScrollHoldRouter> router;
        if (!router)
            router = new ScrollHoldRouter(qGuiApp);
        return router;
    }

    ScrollWindowCoordinator *coordinator(QQuickWindow *window)
    {
        if (auto *existing = m_windows.value(window))
            return existing;
        auto *created = new ScrollWindowCoordinator(window, this);
        m_windows.insert(window, created);
        connect(created, &QObject::destroyed, this, [this, window, created] { remove(window, created); });
        return created;
    }

    void remove(QQuickWindow *window, ScrollWindowCoordinator *coordinator)
    {
        if (m_windows.value(window) == coordinator)
            m_windows.remove(window);
    }

    void pointerEntered(QQuickWindow *window) { m_pointerWindow = window; }

    void pointerLeft(QQuickWindow *window)
    {
        if (m_pointerWindow == window)
            m_pointerWindow = nullptr;
    }

private:
    explicit ScrollHoldRouter(QObject *parent) : QObject(parent)
    {
        auto *adapter = WaylandHoldAdapter::instance();
        connect(adapter, &WaylandHoldAdapter::holdBegan, this, [this](quint32 time, quint32) {
            m_holdWindow = holdWindow();
            m_holdOwner = m_holdWindow ? m_holdWindow->holdOwner() : nullptr;
            if (!m_holdOwner)
                return;
            m_holdGeneration = m_holdWindow->holdGeneration();
            m_holdWindow->holdBegin(time);
        });
        connect(adapter, &WaylandHoldAdapter::holdEnded, this, [this](quint32 time, bool cancelled) {
            const auto window = std::exchange(m_holdWindow, {});
            const auto owner = std::exchange(m_holdOwner, {});
            if (window && owner && window->holdOwner() == owner && window->holdGeneration() == m_holdGeneration)
                window->holdEnd(time, cancelled);
        });
    }

    ScrollWindowCoordinator *holdWindow() const
    {
        if (m_pointerWindow)
            return m_windows.value(m_pointerWindow);

        ScrollWindowCoordinator *recent = nullptr;
        for (auto *window : m_windows) {
            if (window->holdOwner() && (!recent || window->activityTime() > recent->activityTime()))
                recent = window;
        }
        return recent;
    }

    QHash<QQuickWindow *, ScrollWindowCoordinator *> m_windows;
    QPointer<QQuickWindow> m_pointerWindow;
    QPointer<ScrollWindowCoordinator> m_holdWindow;
    QPointer<ScrollBehavior> m_holdOwner;
    quint64 m_holdGeneration = 0;
};

ScrollWindowCoordinator::ScrollWindowCoordinator(QQuickWindow *window, ScrollHoldRouter *router)
    : QObject(window), m_window(window), m_router(router),
      m_fallback(new WheelFallbackItem(window->contentItem()))
{
    window->installEventFilter(this);
    m_fallback->installEventFilter(this);
    connect(window, &QQuickWindow::afterAnimating, this, &ScrollWindowCoordinator::advanceFrame);
}

void ScrollWindowCoordinator::add(ScrollBehavior *behavior)
{
    m_behaviors.append(behavior);
    promote(behavior->target());
}

void ScrollWindowCoordinator::remove(ScrollBehavior *behavior)
{
    m_behaviors.removeOne(behavior);
    if (m_boundCandidate == behavior)
        m_boundCandidate = nullptr;
    if (behavior->target())
        promote(behavior->target());
    if (m_behaviors.isEmpty()) {
        m_window->removeEventFilter(this);
        disconnect(m_window, nullptr, this, nullptr);
        if (m_fallback) {
            // A viewport can detach from a window during Qt's traversal of
            // the root's child list. Leave scene removal out of that traversal.
            m_fallback->removeEventFilter(this);
            m_fallback->deleteLater();
        }
        m_router->remove(m_window, this);
        deleteLater();
    }
}

void ScrollWindowCoordinator::promote(QQuickItem *target)
{
    bool chosen = false;
    for (auto *behavior : std::as_const(m_behaviors)) {
        if (behavior->target() != target)
            continue;
        behavior->setRegistered(!chosen);
        behavior->setDuplicate(chosen);
        chosen = true;
    }
}

void ScrollWindowCoordinator::forgetMotion(ScrollBehavior *behavior)
{
    if (m_motion != behavior)
        return;
    auto sequence = m_sequences.find(m_motionDevice);
    if (sequence != m_sequences.end() && sequence->generation == m_motionGeneration)
        sequence->route = Route::Passthrough;
    m_motion = nullptr;
    m_motionDevice = nullptr;
}

void ScrollWindowCoordinator::cancelInput()
{
    m_sequences.clear();
    m_boundCandidate = nullptr;
    m_candidateEvent = nullptr;
    if (m_motion)
        m_motion->cancel();
}

bool ScrollWindowCoordinator::eventFilter(QObject *watched, QEvent *event)
{
    if (watched == m_fallback)
        return event->type() == QEvent::Wheel && fallbackWheel(static_cast<QWheelEvent *>(event));

    switch (event->type()) {
    case QEvent::Wheel:
        return windowWheel(static_cast<QWheelEvent *>(event));
    case QEvent::Enter:
        m_router->pointerEntered(m_window);
        break;
    case QEvent::Leave:
        m_router->pointerLeft(m_window);
        break;
    case QEvent::Hide:
    case QEvent::WindowDeactivate:
        m_router->pointerLeft(m_window);
        cancelInput();
        break;
    case QEvent::Expose:
        if (!m_window->isExposed())
            cancelInput();
        break;
    case QEvent::MouseButtonPress:
    case QEvent::KeyPress:
    case QEvent::TouchBegin:
        cancelInput();
        break;
    default:
        break;
    }
    return false;
}

bool ScrollWindowCoordinator::windowWheel(QWheelEvent *event)
{
    WaylandHoldAdapter::instance()->ensureConnected();
    m_candidateEvent = nullptr;
    m_boundCandidate = nullptr;
    const auto *device = event->pointingDevice();
    switch (event->phase()) {
    case Qt::ScrollBegin:
        // Wayland can deliver the zero-delta Begin twice.
        if (!m_sequences.contains(device))
            m_sequences.insert(device, {++m_nextGeneration, double(event->timestamp())});
        return false;
    case Qt::ScrollEnd: {
        const auto sequence = m_sequences.find(device);
        if (sequence != m_sequences.end()) {
            const bool ownsEnd = sequence->route == Route::Owned && m_motion && m_motionDevice == device
                && m_motionGeneration == sequence->generation;
            m_sequences.erase(sequence);
            if (ownsEnd)
                m_motion->finishContact(double(event->timestamp()), monotonicMs());
        }
        return false;
    }
    case Qt::NoScrollPhase:
    case Qt::ScrollMomentum:
        cancelInput();
        return false;
    case Qt::ScrollUpdate:
        break;
    }

    auto sequence = m_sequences.find(device);
    if (sequence == m_sequences.end())
        return false;
    const QPointF delta = preciseWheelDelta(*event);
    if (sequence->route == Route::Owned && m_motion) {
        m_motion->applyContact(-delta.y() * ScrollConstants::contactGain, double(event->timestamp()));
        event->accept();
        return true;
    }
    if (sequence->route == Route::Pending && !delta.isNull()) {
        if (sequence->firstUpdateSeen) {
            // No IA target owned the previous update. A native target could
            // have accepted it, so keep this sequence native until End.
            sequence->route = Route::Passthrough;
        } else {
            sequence->firstUpdateSeen = true;
            m_candidateEvent = event;
        }
    }
    return false;
}

bool ScrollWindowCoordinator::itemWheel(ScrollBehavior *behavior, QWheelEvent *event)
{
    if (event != m_candidateEvent || !behavior->eligible())
        return false;
    auto sequence = m_sequences.find(event->pointingDevice());
    if (sequence == m_sequences.end() || sequence->route != Route::Pending)
        return false;

    const QPointF raw = preciseWheelDelta(*event);
    if (classifyScrollAxis(raw.x(), raw.y()) == AxisClass::Horizontal) {
        sequence->route = Route::Passthrough;
        return false;
    }
    const double delta = -raw.y() * ScrollConstants::contactGain;
    if (behavior->canMove(delta))
        return latch(behavior, event, *sequence, delta);

    // Let Qt try the native ancestors. Keep the outermost eligible candidate
    // along this branch to bounce if every remaining receiver ignores it.
    if (behavior->canOverscroll()
        && (!m_boundCandidate || behavior->target()->isAncestorOf(m_boundCandidate->target())))
        m_boundCandidate = behavior;
    event->ignore();
    return true;
}

bool ScrollWindowCoordinator::fallbackWheel(QWheelEvent *event)
{
    if (event != m_candidateEvent || !m_boundCandidate)
        return false;
    auto sequence = m_sequences.find(event->pointingDevice());
    if (sequence == m_sequences.end() || sequence->route != Route::Pending
        || !m_boundCandidate->eligible() || !m_boundCandidate->canOverscroll())
        return false;
    return latch(m_boundCandidate, event, *sequence, -preciseWheelDelta(*event).y() * ScrollConstants::contactGain);
}

bool ScrollWindowCoordinator::scrollViewWheel(ScrollBehavior *behavior, QWheelEvent *event) const
{
    if (event != m_candidateEvent || !m_boundCandidate)
        return false;
    auto *viewport = behavior->target();
    auto *candidate = m_boundCandidate->target();
    if (viewport != candidate && !viewport->isAncestorOf(candidate))
        return false;
    // The ScrollView wrapper accepts even when its Flickable has declined
    // the update. Skip that no-op so Qt can finish visiting native targets.
    event->ignore();
    return true;
}

bool ScrollWindowCoordinator::latch(ScrollBehavior *behavior, QWheelEvent *event, Sequence &sequence, double delta)
{
    const auto generation = sequence.generation;
    const auto beginTime = sequence.beginTime;
    sequence.route = Route::Owned;
    if (m_motion && m_motion != behavior)
        m_motion->cancel();
    m_motion = behavior;
    m_motionDevice = event->pointingDevice();
    m_motionGeneration = generation;
    m_activityTime = monotonicMs();
    const QPointer<ScrollBehavior> owner(behavior);
    owner->startContact(beginTime);
    if (owner)
        owner->applyContact(delta, double(event->timestamp()));
    event->accept();
    return true;
}

bool ScrollWindowCoordinator::animating() const
{
    return m_motion && m_motion->active() && m_motion->m_phase != ScrollBehavior::Phase::Contact;
}

void ScrollWindowCoordinator::requestFrame()
{
    if (!animating() || m_frameQueued)
        return;
    m_frameQueued = true;
    // Request the next frame after this render-loop step has returned.
    QMetaObject::invokeMethod(this, [this] {
        m_frameQueued = false;
        if (animating())
            m_window->update();
    }, Qt::QueuedConnection);
}

void ScrollWindowCoordinator::advanceFrame()
{
    if (m_motion)
        m_motion->advance(monotonicMs());
    requestFrame();
}

ScrollBehavior *ScrollWindowCoordinator::holdOwner() const
{
    if (!m_motion || m_motion->m_phase == ScrollBehavior::Phase::Bounce)
        return nullptr;
    return m_motion;
}

void ScrollWindowCoordinator::holdBegin(quint32 time)
{
    m_motion->m_touch.onHoldBegin(holdTime(time));
}

void ScrollWindowCoordinator::holdEnd(quint32 time, bool cancelled)
{
    m_motion->m_touch.onHoldEnd(holdTime(time), cancelled);
}

struct ScrollBehavior::ViewportProperties {
    explicit ViewportProperties(const QMetaObject *type)
        : y(propertyOf(type, "contentY")), height(propertyOf(type, "contentHeight")),
          content(propertyOf(type, "contentItem")), originY(propertyOf(type, "originY")),
          topMargin(propertyOf(type, "topMargin")), bottomMargin(propertyOf(type, "bottomMargin")),
          width(propertyOf(type, "contentWidth")), originX(propertyOf(type, "originX")),
          leftMargin(propertyOf(type, "leftMargin")), rightMargin(propertyOf(type, "rightMargin")),
          interactive(propertyOf(type, "interactive")), direction(propertyOf(type, "flickableDirection")),
          snap(propertyOf(type, "snapMode")), highlight(propertyOf(type, "highlightRangeMode")),
          verticalOnly(enumValue(direction, "VerticalFlick", 2)),
          horizontalOnly(enumValue(direction, "HorizontalFlick", 1))
    {}

    bool valid() const { return y.isWritable() && height.isValid() && content.isValid(); }

    QMetaProperty y, height, content, originY, topMargin, bottomMargin;
    QMetaProperty width, originX, leftMargin, rightMargin, interactive, direction, snap, highlight;
    int verticalOnly, horizontalOnly;
};

void ScrollOverscrollTransform::applyTo(QMatrix4x4 *matrix) const
{
    matrix->translate(0.0f, static_cast<float>(m_offset));
}

void ScrollOverscrollTransform::setOffset(qreal offset)
{
    m_offset = offset;
    update();
}

ScrollBehavior::ScrollBehavior(QObject *parent) : QObject(parent) {}

ScrollBehavior::~ScrollBehavior()
{
    // Detach the transform/registration without sending QML signals from a
    // partially destroyed object.
    if (m_coordinator) {
        m_coordinator->forgetMotion(this);
        m_coordinator->remove(this);
    }
}

void ScrollBehavior::classBegin()
{
    m_complete = false;
}

void ScrollBehavior::componentComplete()
{
    m_complete = true;
    if (!m_source)
        setSource(nullptr);
    updateRegistration();
}

QString ScrollBehavior::phase() const
{
    switch (m_phase) {
    case Phase::Idle: return QStringLiteral("idle");
    case Phase::Contact: return QStringLiteral("contact");
    case Phase::Coast: return QStringLiteral("coast");
    case Phase::HoldDecay: return QStringLiteral("holdDecay");
    case Phase::Bounce: return QStringLiteral("bounce");
    }
    Q_UNREACHABLE_RETURN({});
}

QVariantList ScrollBehavior::diagnostics() const
{
    QVariantList result = m_coastOverride.diagnostics + m_holdOverride.diagnostics;
    if (m_duplicate) {
        result.append(TokenSchema::diagnostic(QStringLiteral("target"), QStringLiteral("duplicate-target"),
            QStringLiteral("An enabled IAScrollBehavior already owns this target.")));
    }
    return result;
}

void ScrollBehavior::setTarget(QQuickItem *target)
{
    if (m_target == target)
        return;
    detach();
    if (m_target)
        disconnect(m_target, nullptr, this, nullptr);
    m_target = target;
    m_properties.reset();
    if (target) {
        m_properties = std::make_unique<ViewportProperties>(target->metaObject());
        connect(target, &QQuickItem::windowChanged, this, &ScrollBehavior::updateRegistration);
        connect(target, &QQuickItem::visibleChanged, this, &ScrollBehavior::eligibilityChanged);
        connect(target, &QQuickItem::enabledChanged, this, &ScrollBehavior::eligibilityChanged);
        connect(target, &QQuickItem::widthChanged, this, &ScrollBehavior::eligibilityChanged);
        connect(target, &QQuickItem::heightChanged, this, &ScrollBehavior::eligibilityChanged);
        connect(target, &QObject::destroyed, this, [this] {
            detach();
            m_properties.reset();
            emit targetChanged();
        });
        observeProperty(target, m_properties->y, "positionChanged()");
        for (const auto &property : {m_properties->interactive, m_properties->direction, m_properties->snap,
                                     m_properties->highlight, m_properties->width, m_properties->height,
                                     m_properties->leftMargin, m_properties->rightMargin,
                                     m_properties->topMargin, m_properties->bottomMargin})
            observeProperty(target, property, "eligibilityChanged()");
    }
    updateRegistration();
    emit targetChanged();
}

void ScrollBehavior::observeProperty(QObject *object, const QMetaProperty &property, const char *slot)
{
    if (property.hasNotifySignal())
        connect(object, property.notifySignal(), this, metaObject()->method(metaObject()->indexOfSlot(slot)));
}

void ScrollBehavior::setScrollView(QQuickItem *view)
{
    if (m_scrollView == view)
        return;
    cancel();
    const bool registered = bool(m_transform);
    setRegistered(false);
    if (m_scrollView)
        disconnect(m_scrollView, nullptr, this, nullptr);
    m_scrollView = view;
    if (view)
        observeProperty(view, propertyOf(view->metaObject(), "wheelEnabled"), "eligibilityChanged()");
    setRegistered(registered);
    emit scrollViewChanged();
}

Appearance *ScrollBehavior::defaultSource() const
{
    if (auto *engine = qmlEngine(this))
        return engine->singletonInstance<Appearance *>("InterActive.Foundation", "Appearance");
    return nullptr;
}

void ScrollBehavior::setSource(Appearance *source)
{
    if (!source && m_complete)
        source = defaultSource();
    if (m_source == source)
        return;
    if (m_source) {
        disconnect(m_source->motion(), nullptr, this, nullptr);
        disconnect(m_source, nullptr, this, nullptr);
    }
    m_source = source;
    if (source) {
        connect(source->motion(), &TokenGroup::changed, this, &ScrollBehavior::updateDecay);
        connect(source, &Appearance::reducedMotionChanged, this, &ScrollBehavior::updateOverscrollEligibility);
        connect(source, &QObject::destroyed, this, [this] {
            updateDecay();
            updateOverscrollEligibility();
            emit sourceChanged();
        });
    }
    updateDecay();
    updateOverscrollEligibility();
    emit sourceChanged();
}

void ScrollBehavior::setEnabled(bool enabled)
{
    if (m_enabled == enabled)
        return;
    m_enabled = enabled;
    updateRegistration();
    emit enabledChanged();
}

void ScrollBehavior::setOverscrollEnabled(bool enabled)
{
    if (m_overscrollEnabled == enabled)
        return;
    m_overscrollEnabled = enabled;
    updateOverscrollEligibility();
    emit overscrollEnabledChanged();
}

void ScrollBehavior::setCoastDecay(qreal value)
{
    setDecayOverride(m_coastOverride, QStringLiteral("scrollCoastDecay"), QStringLiteral("coastDecay"), value);
}

void ScrollBehavior::setHoldDecay(qreal value)
{
    setDecayOverride(m_holdOverride, QStringLiteral("scrollHoldDecay"), QStringLiteral("holdDecay"), value);
}

void ScrollBehavior::setDecayOverride(DecayOverride &override, const QString &token, const QString &path, qreal value)
{
    const auto before = diagnostics();
    QVariant normalized;
    override.diagnostics.clear();
    if (TokenSchema::validate(QStringLiteral("motion"), token, value, &normalized, &override.diagnostics, path, true))
        override.value = normalized.toDouble();
    updateDecay();
    if (before != diagnostics())
        emit diagnosticsChanged();
}

void ScrollBehavior::resetCoastDecay()
{
    clearOverrides(&m_coastOverride);
}

void ScrollBehavior::resetHoldDecay()
{
    clearOverrides(&m_holdOverride);
}

void ScrollBehavior::resetOverrides()
{
    clearOverrides(&m_coastOverride, &m_holdOverride);
}

void ScrollBehavior::clearOverrides(DecayOverride *first, DecayOverride *second)
{
    const auto before = diagnostics();
    *first = {};
    if (second)
        *second = {};
    updateDecay();
    if (before != diagnostics())
        emit diagnosticsChanged();
}

void ScrollBehavior::updateDecay()
{
    const auto *motion = m_source ? m_source->motion() : nullptr;
    const auto coast = m_coastOverride.value.value_or(motion ? motion->scrollCoastDecay() : 3);
    const auto hold = m_holdOverride.value.value_or(motion ? motion->scrollHoldDecay() : 30);
    const bool coastChanged = coast != m_coastDecay;
    const bool holdChanged = hold != m_holdDecay;
    // Coast is a right-endpoint step from the previous frame's current state.
    // Only analytic braking has a fixed origin that needs an explicit rebase.
    if ((coastChanged || holdChanged) && m_phase == Phase::HoldDecay)
        rebaseHold();
    m_coastDecay = coast;
    m_holdDecay = hold;
    if (coastChanged)
        emit coastDecayChanged();
    if (holdChanged)
        emit holdDecayChanged();
}

void ScrollBehavior::updateRegistration()
{
    auto *window = m_complete && m_enabled && m_target && m_properties && m_properties->valid()
            && supportsTrackpadScrolling()
        ? m_target->window() : nullptr;
    if (m_coordinator && m_coordinator->parent() == window)
        return;
    detach();
    if (window) {
        m_coordinator = ScrollHoldRouter::instance()->coordinator(window);
        m_coordinator->add(this);
    }
}

void ScrollBehavior::detach()
{
    cancel();
    setRegistered(false);
    const auto coordinator = std::exchange(m_coordinator, {});
    if (coordinator)
        coordinator->remove(this);
    setDuplicate(false);
}

void ScrollBehavior::setRegistered(bool registered)
{
    if (!registered) {
        if (m_target)
            m_target->removeEventFilter(this);
        if (m_scrollView)
            m_scrollView->removeEventFilter(this);
        m_transform.reset();
        return;
    }
    if (m_transform)
        return;
    if (auto *content = m_properties->content.read(m_target).value<QQuickItem *>()) {
        m_transform = std::make_unique<ScrollOverscrollTransform>();
        m_transform->appendToItem(content);
        m_target->installEventFilter(this);
        if (m_scrollView)
            m_scrollView->installEventFilter(this);
    }
}

void ScrollBehavior::setDuplicate(bool duplicate)
{
    if (m_duplicate == duplicate)
        return;
    m_duplicate = duplicate;
    emit diagnosticsChanged();
}

bool ScrollBehavior::eventFilter(QObject *watched, QEvent *event)
{
    if (!m_coordinator || event->type() != QEvent::Wheel)
        return false;
    if (watched == m_target)
        return m_coordinator->itemWheel(this, static_cast<QWheelEvent *>(event));
    if (watched == m_scrollView)
        return m_coordinator->scrollViewWheel(this, static_cast<QWheelEvent *>(event));
    return false;
}

bool ScrollBehavior::eligible() const
{
    if (!m_transform || !m_target || !m_target->isVisible() || !m_target->isEnabled()
        || (m_scrollView && !m_scrollView->property("wheelEnabled").toBool())
        || !m_properties->interactive.read(m_target).toBool()
        || m_properties->snap.read(m_target).toInt() != 0
        || m_properties->highlight.read(m_target).toInt() == 2)
        return false;

    const int direction = m_properties->direction.read(m_target).toInt();
    const auto horizontal = clampViewportExtents(m_properties->originX.read(m_target).toDouble(),
        m_properties->width.read(m_target).toDouble(), m_properties->leftMargin.read(m_target).toDouble(),
        m_properties->rightMargin.read(m_target).toDouble(), m_target->width());
    return direction != m_properties->horizontalOnly
        && (direction == m_properties->verticalOnly || horizontal.maxY == horizontal.minY);
}

void ScrollBehavior::eligibilityChanged()
{
    if (active() && !eligible())
        cancel();
    else
        updateOverscrollEligibility();
}

void ScrollBehavior::updateOverscrollEligibility()
{
    if (m_overscroll == 0 && m_phase != Phase::Bounce)
        return;
    if (!canOverscroll()) {
        if (m_phase == Phase::Bounce)
            cancel();
        else
            setOverscroll(0);
    }
}

ViewportExtents ScrollBehavior::extents() const
{
    return clampViewportExtents(m_properties->originY.read(m_target).toDouble(),
        m_properties->height.read(m_target).toDouble(), m_properties->topMargin.read(m_target).toDouble(),
        m_properties->bottomMargin.read(m_target).toDouble(), m_target->height());
}

bool ScrollBehavior::canMove(double delta) const
{
    const auto bounds = extents();
    const double y = active() ? m_model : position();
    return delta > 0 ? y < bounds.maxY : delta < 0 && y > bounds.minY;
}

bool ScrollBehavior::canOverscroll() const
{
    return m_target && m_target->height() > 0
        && allowsOverscroll(m_overscrollEnabled, m_source && m_source->reducedMotion(), extents());
}

double ScrollBehavior::position() const
{
    return m_properties->y.read(m_target).toDouble();
}

void ScrollBehavior::positionChanged()
{
    if (active() && !m_writing && std::abs(position() - m_lastWritten) > 0.51)
        cancel();
}

void ScrollBehavior::writePosition(double requested)
{
    const auto bounds = extents();
    m_model = std::clamp(requested, bounds.minY, bounds.maxY);
    m_lastWritten = std::clamp(std::round(m_model), bounds.minY, bounds.maxY);
    const auto target = m_target;
    {
        const QScopedValueRollback writing(m_writing, true);
        m_properties->y.write(target, m_lastWritten);
    }
    if (target && target == m_target)
        positionChanged();
}

void ScrollBehavior::startContact(double beginTime)
{
    if (!m_target)
        return;
    const bool takeover = m_phase == Phase::Coast || m_phase == Phase::HoldDecay || m_phase == Phase::Bounce;
    m_bankedVelocity = m_phase == Phase::Coast ? m_velocity : 0;
    if (m_target->property("flicking").toBool())
        QMetaObject::invokeMethod(m_target, "cancelFlick");
    if (!takeover)
        m_model = position();
    m_lastWritten = position();
    m_samples = {};
    m_lastInput = beginTime;
    m_contactDirection = 0;
    m_velocity = 0;
    recordVelocitySample(m_samples, beginTime, position() - m_offset);
    m_touch.onTakeover();
    setPhase(Phase::Contact);
}

void ScrollBehavior::applyContact(double delta, double time)
{
    if (m_phase != Phase::Contact || !eligible()) {
        cancel();
        return;
    }
    if (m_contactDirection * delta < 0) {
        m_samples = {};
        recordVelocitySample(m_samples, m_lastInput, position() - m_offset);
    }
    if (delta != 0)
        m_contactDirection = delta;

    double overscroll = m_overscroll;
    if (overscroll * delta < 0) {
        const double used = std::copysign(std::min(std::abs(overscroll), std::abs(delta)), delta);
        overscroll += used;
        delta -= used;
    }
    const double requested = m_model + delta;
    writePosition(requested);
    if (m_phase != Phase::Contact)
        return;
    if (canOverscroll())
        overscroll += computeOverscrollIncrement(requested - m_model, overscroll, m_target->height());
    setOverscroll(overscroll);
    if (m_phase == Phase::Contact) {
        recordVelocitySample(m_samples, time, position() - m_offset);
        m_lastInput = time;
    }
}

void ScrollBehavior::finishContact(double time, double now)
{
    if (m_phase != Phase::Contact)
        return;
    m_velocity = accumulateReflickVelocity(estimateFirefoxReleaseVelocity(m_samples, time), m_bankedVelocity);
    m_bankedVelocity = 0;
    if (m_overscroll != 0) {
        startBounce(now);
        return;
    }
    const auto *window = m_target ? m_target->window() : nullptr;
    const double dpr = window ? window->devicePixelRatio() : 1;
    if (!shouldStartCoast(m_velocity, dpr) || !canMove(m_velocity)) {
        cancel();
        return;
    }
    m_lastFrame = now;
    m_touch.onScrollEnd(true);
    setPhase(Phase::Coast);
}

void ScrollBehavior::advance(double now)
{
    if (m_phase == Phase::Idle || m_phase == Phase::Contact)
        return;
    if (!eligible() || now - m_lastFrame > ScrollConstants::holdTimeoutMs * 2) {
        cancel();
        return;
    }
    const double dt = now - m_lastFrame;
    if (dt <= 0)
        return;
    m_lastFrame = now;
    if (m_phase == Phase::Bounce) {
        const auto step = stepOverscrollSpring(m_spring, dt / 1000);
        if (step.stopped)
            cancel();
        else
            setOverscroll(step.position);
        return;
    }

    const Phase phase = m_phase;
    const double stopSpeed = ScrollConstants::stopSpeedPxPerSec;
    const auto step = phase == Phase::Coast
        ? stepFirefoxCoast(m_model, m_velocity, dt, m_coastDecay, stopSpeed)
        : stepHoldDecay(m_hold, now - m_hold.startTimeMs, m_holdDecay, stopSpeed);
    m_velocity = step.velocity;
    writePosition(step.position);
    if (m_phase != phase)
        return;
    if (step.stopped || !canMove(m_velocity)) {
        if (!step.stopped && phase == Phase::Coast)
            startBounce(now);
        else
            cancel();
    } else if (m_touch.onFrame(now)) {
        rebaseHold();
        setPhase(Phase::HoldDecay);
    }
}

void ScrollBehavior::startBounce(double now)
{
    if (!canOverscroll()) {
        cancel();
        return;
    }
    m_touch.onCancel();
    m_spring = startOverscrollSpring(m_overscroll, m_velocity);
    m_lastFrame = now;
    setPhase(Phase::Bounce);
}

void ScrollBehavior::rebaseHold()
{
    m_hold = rebaseHoldDecay(m_model, m_velocity, m_lastFrame);
}

void ScrollBehavior::setPhase(Phase phase)
{
    if (m_phase == phase)
        return;
    const bool wasActive = active();
    m_phase = phase;
    if (m_coordinator)
        m_coordinator->requestFrame();
    emit phaseChanged();
    if (wasActive != active()) {
        emit activeChanged();
        if (active())
            emit movementStarted();
        else
            emit movementEnded();
    }
}

void ScrollBehavior::setOverscroll(double position)
{
    m_overscroll = position;
    const qreal offset = -std::round(position);
    if (m_offset == offset)
        return;
    m_offset = offset;
    if (m_transform)
        m_transform->setOffset(offset);
    emit overscrollOffsetChanged();
}

void ScrollBehavior::cancel()
{
    m_touch.onCancel();
    m_bankedVelocity = 0;
    m_velocity = 0;
    if (m_coordinator)
        m_coordinator->forgetMotion(this);
    setOverscroll(0);
    setPhase(Phase::Idle);
}

} // namespace InterActive
