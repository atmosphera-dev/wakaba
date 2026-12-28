// SPDX-License-Identifier: LGPL-3.0-or-later
#include "ScrollPhysics.h"

#include <algorithm>
#include <cmath>

namespace InterActive::ScrollPhysics {

double normalizeWaylandWheelDelta(double pixelDelta, double angleDelta, bool useWaylandAngle)
{
    return useWaylandAngle && angleDelta != 0 ? angleDelta / 12.0 : pixelDelta;
}

AxisClass classifyScrollAxis(double dx, double dy)
{
    if (dx == 0 && dy == 0)
        return AxisClass::None;
    return std::abs(dx) > std::abs(dy) ? AxisClass::Horizontal : AxisClass::Vertical;
}

void recordVelocitySample(VelocityTracker &tracker, double timeMs, double positionPx)
{
    if (!tracker.baseline) {
        tracker.baseline = VelocityTracker::Sample{timeMs, positionPx};
        return;
    }

    // Keep the baseline across short intervals so the next valid interval
    // contains all their displacement.
    const double dtMs = timeMs - tracker.baseline->timeMs;
    if (dtMs <= ScrollConstants::minIntervalMs)
        return;

    if (tracker.intervalCount == tracker.intervals.size())
        std::move(tracker.intervals.begin() + 1, tracker.intervals.end(), tracker.intervals.begin());
    else
        ++tracker.intervalCount;
    tracker.intervals[tracker.intervalCount - 1] = {
        timeMs, (positionPx - tracker.baseline->positionPx) * 1000.0 / dtMs};
    tracker.baseline = VelocityTracker::Sample{timeMs, positionPx};
}

double estimateFirefoxReleaseVelocity(const VelocityTracker &tracker, double releaseTimeMs)
{
    double total = 0;
    std::size_t count = 0;
    for (std::size_t index = 0; index < tracker.intervalCount; ++index) {
        const auto &interval = tracker.intervals[index];
        const double age = releaseTimeMs - interval.endTimeMs;
        if (age >= 0 && age < ScrollConstants::velocityWindowMs) {
            total += interval.velocity;
            ++count;
        }
    }
    return count != 0 ? total / static_cast<double>(count) : 0;
}

bool shouldStartCoast(double velocityPxPerSec, double devicePixelRatio)
{
    return std::abs(velocityPxPerSec) > ScrollConstants::coastEntrySpeedAtScale1 / std::max(1.0, devicePixelRatio);
}

MotionStep stepFirefoxCoast(double model, double velocity, double dtMs, double decayRate, double stopSpeed)
{
    const double dtSeconds = std::max(0.0, dtMs) / 1000.0;
    velocity *= std::exp(-decayRate * dtSeconds);
    if (std::abs(velocity) <= stopSpeed)
        return {model, velocity, true};
    return {model + velocity * dtSeconds, velocity, false};
}

HoldDecayState rebaseHoldDecay(double currentModel, double currentVelocity, double nowMs)
{
    return {currentModel, currentVelocity, nowMs};
}

MotionStep stepHoldDecay(const HoldDecayState &state, double elapsedMs, double holdDecayRate, double stopSpeed)
{
    const double exponent = -holdDecayRate * std::max(0.0, elapsedMs) / 1000.0;
    const double velocity = state.startVelocity * std::exp(exponent);
    const double position = state.origin - state.startVelocity / holdDecayRate * std::expm1(exponent);
    return {position, velocity, std::abs(velocity) <= stopSpeed};
}

ViewportExtents clampViewportExtents(double originY, double contentHeight, double topMargin,
                                    double bottomMargin, double viewportHeight)
{
    const double minY = originY - topMargin;
    return {minY, std::max(minY, originY + contentHeight + bottomMargin - viewportHeight)};
}

bool allowsOverscroll(bool enabled, bool reducedMotion, const ViewportExtents &extents)
{
    return enabled && !reducedMotion && extents.minY < extents.maxY;
}

double computeOverscrollIncrement(double requestedOutwardDelta, double currentOverscroll, double viewportHeight)
{
    if (viewportHeight <= 0)
        return 0;

    const double resistance = std::max(0.0, (1.0 - std::abs(currentOverscroll) / viewportHeight) / 16.0);
    const double cap = ScrollConstants::overscrollMaxStepPx;
    return std::clamp(requestedOutwardDelta * resistance, -cap, cap);
}

OverscrollSpring startOverscrollSpring(double position, double initialVelocity)
{
    const double cap = ScrollConstants::overscrollMaxReturnSpeed;
    const OverscrollSpring::Sample initial{position, std::clamp(initialVelocity / 2.0, -cap, cap)};
    return {initial, initial, 1.0, position != 0 ? position : initialVelocity};
}

MotionStep stepOverscrollSpring(OverscrollSpring &spring, double dtSeconds)
{
    constexpr double step = 1.0 / 120.0;
    const double damping = 2.0 * ScrollConstants::overscrollDampingRatio
        * std::sqrt(ScrollConstants::overscrollStiffness);
    const auto derivative = [damping](OverscrollSpring::Sample state, double dt,
                                      OverscrollSpring::Sample slope) -> OverscrollSpring::Sample {
        const double position = state.position + dt * slope.position;
        const double velocity = state.velocity + dt * slope.velocity;
        return {velocity, -ScrollConstants::overscrollStiffness * position - damping * velocity};
    };

    // Integrate only in fixed increments; interpolate their two endpoints at
    // presentation so a different render loop does not change the spring.
    for (spring.progress += std::max(0.0, dtSeconds) / step; spring.progress > 1.0; spring.progress -= 1.0) {
        spring.previous = spring.next;
        const auto a = derivative(spring.next, 0, {});
        const auto b = derivative(spring.next, step / 2, a);
        const auto c = derivative(spring.next, step / 2, b);
        const auto d = derivative(spring.next, step, c);
        spring.next.position += step / 6 * (a.position + 2 * b.position + 2 * c.position + d.position);
        spring.next.velocity += step / 6 * (a.velocity + 2 * b.velocity + 2 * c.velocity + d.velocity);
    }
    const double weight = spring.progress;
    const double position = spring.previous.position * (1 - weight) + spring.next.position * weight;
    const double velocity = spring.previous.velocity * (1 - weight) + spring.next.velocity * weight;
    if (position * spring.outwardDirection < 0 || (std::abs(position) < 1 && std::abs(velocity) <= 2)) {
        spring = startOverscrollSpring(0, 0);
        return {0, 0, true};
    }
    return {position, velocity, false};
}

double accumulateReflickVelocity(double freshVelocity, double bankedVelocity)
{
    constexpr double threshold = ScrollConstants::boostThresholdRatio;
    if (bankedVelocity == 0 || std::signbit(freshVelocity) != std::signbit(bankedVelocity)
        || std::abs(freshVelocity) < std::abs(bankedVelocity * threshold))
        return freshVelocity;

    const double boost = (freshVelocity - bankedVelocity * threshold) / (bankedVelocity * (1 - threshold));
    return freshVelocity + bankedVelocity * std::min(boost, ScrollConstants::boostCap);
}

void TouchEpisode::onHoldBegin(double timeMs)
{
    // During Contact the hold can lead the queued ScrollEnd. Carry the same
    // wire deadline into Coast, including across cancelled replacement holds.
    if (!m_deadlineMs && (m_stage == Stage::Contact || m_stage == Stage::Coast))
        m_deadlineMs = timeMs + ScrollConstants::holdTimeoutMs;
}

void TouchEpisode::onHoldEnd(double timeMs, bool cancelled)
{
    if (!cancelled && m_stage != Stage::Braking && m_deadlineMs && timeMs < *m_deadlineMs)
        m_deadlineMs.reset();
}

void TouchEpisode::onScrollEnd(bool coastStarted)
{
    if (m_stage != Stage::Contact)
        return;
    if (coastStarted)
        m_stage = Stage::Coast;
    else
        onCancel();
}

bool TouchEpisode::onFrame(double timeMs)
{
    if (m_stage != Stage::Coast || !m_deadlineMs || timeMs < *m_deadlineMs)
        return false;

    m_stage = Stage::Braking;
    m_deadlineMs.reset();
    return true;
}

void TouchEpisode::onTakeover()
{
    m_stage = Stage::Contact;
    m_deadlineMs.reset();
}

void TouchEpisode::onCancel()
{
    m_stage = Stage::Idle;
    m_deadlineMs.reset();
}

} // namespace InterActive::ScrollPhysics
