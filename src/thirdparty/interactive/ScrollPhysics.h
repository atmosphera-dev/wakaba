// SPDX-License-Identifier: LGPL-3.0-or-later
#pragma once

#include <array>
#include <cstddef>
#include <optional>

namespace InterActive::ScrollPhysics {

struct ScrollConstants {
    static constexpr double contactGain = 4.0;
    static constexpr double holdTimeoutMs = 150.0;
    static constexpr double stopSpeedPxPerSec = 10.0;
    static constexpr double coastEntrySpeedAtScale1 = 500.0;
    static constexpr double velocityWindowMs = 100.0;
    static constexpr double minIntervalMs = 5.0;
    static constexpr std::size_t maxIntervals = 5;
    static constexpr double boostThresholdRatio = 0.33;
    static constexpr double boostCap = 6.0;
    static constexpr double overscrollMaxStepPx = 8.0;
    static constexpr double overscrollStiffness = 200.0;
    static constexpr double overscrollDampingRatio = 1.1;
    static constexpr double overscrollMaxReturnSpeed = 10000.0;
};

enum class AxisClass { None, Vertical, Horizontal };

double normalizeWaylandWheelDelta(double pixelDelta, double angleDelta, bool useWaylandAngle);
AxisClass classifyScrollAxis(double dx, double dy);

struct VelocityTracker {
    struct Sample {
        double timeMs;
        double positionPx;
    };
    struct Interval {
        double endTimeMs;
        double velocity;
    };
    std::optional<Sample> baseline;
    std::array<Interval, ScrollConstants::maxIntervals> intervals{};
    std::size_t intervalCount = 0;
};

void recordVelocitySample(VelocityTracker &tracker, double timeMs, double positionPx);
double estimateFirefoxReleaseVelocity(const VelocityTracker &tracker, double releaseTimeMs);
bool shouldStartCoast(double velocityPxPerSec, double devicePixelRatio);

struct MotionStep {
    double position;
    double velocity;
    bool stopped;
};

MotionStep stepFirefoxCoast(double model, double velocity, double dtMs, double decayRate, double stopSpeed);

struct HoldDecayState {
    double origin;
    double startVelocity;
    double startTimeMs;
};

HoldDecayState rebaseHoldDecay(double currentModel, double currentVelocity, double nowMs);
MotionStep stepHoldDecay(const HoldDecayState &state, double elapsedMs, double holdDecayRate, double stopSpeed);

struct ViewportExtents {
    double minY;
    double maxY;
};

ViewportExtents clampViewportExtents(double originY, double contentHeight, double topMargin,
                                    double bottomMargin, double viewportHeight);
bool allowsOverscroll(bool enabled, bool reducedMotion, const ViewportExtents &extents);
double computeOverscrollIncrement(double requestedOutwardDelta, double currentOverscroll, double viewportHeight);

struct OverscrollSpring {
    struct Sample {
        double position;
        double velocity;
    };
    Sample previous;
    Sample next;
    double progress;
    double outwardDirection;
};

OverscrollSpring startOverscrollSpring(double position, double initialVelocity);
MotionStep stepOverscrollSpring(OverscrollSpring &spring, double dtSeconds);
double accumulateReflickVelocity(double freshVelocity, double bankedVelocity);

class TouchEpisode
{
public:
    void onHoldBegin(double timeMs);
    void onHoldEnd(double timeMs, bool cancelled);
    void onScrollEnd(bool coastStarted);
    bool onFrame(double timeMs);
    void onTakeover();
    void onCancel();

private:
    enum class Stage { Idle, Contact, Coast, Braking };
    Stage m_stage = Stage::Idle;
    std::optional<double> m_deadlineMs;
};

} // namespace InterActive::ScrollPhysics
