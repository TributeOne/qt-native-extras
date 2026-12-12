// SPDX-License-Identifier: BSD-3-Clause
// Derived from Flutter (https://github.com/flutter/flutter): a C++ port of the behavior,
// constants and formulas of Flutter 3.41.7's scroll physics: on iOS BouncingScrollPhysics
// with its friction and spring simulations and velocity tracking (and the fast deceleration
// rate and velocity tracker of macOS, for trackpad scrolling), on Android
// ClampingScrollPhysics with its fling simulation, the plain velocity tracker and the
// stretch of the StretchingOverscrollIndicator.
// Copyright 2014 The Flutter Authors. All rights reserved. Used under the BSD 3-Clause
// License, see THIRD_PARTY_NOTICES.md. The Qt integration and all changes are part of this
// project (BSD-3-Clause, see LICENSE).

#pragma once

#include <array>
#include <cmath>
#include <limits>
#include <optional>
#include <variant>

// Port of Flutter 3.41.7's iOS scroll physics (BouncingScrollPhysics, decelerationRate
// normal, and the fast rate macOS uses) and, in the last part of this file, of its Android
// scroll behavior, following
// docs/flutter-reference.md and tools/flutter_ref.py line by line. No Qt in
// here: PlatformScroller feeds it touch deltas and frame times and writes the result back.
// Units: logical pixels, seconds for simulations, milliseconds for event timestamps.
// `pixels` grows towards the end of the content (Qt's contentY); a finger delta is
// positive when the finger moves down.
namespace flutter {

constexpr double kInf = std::numeric_limits<double>::infinity();

constexpr double kTouchSlop = 18.0;                 // gestures/constants.dart:65
// kPressTimeout, in ms: a tap recognizer's deadline before it sends tap down while the
// arena is undecided (gestures/constants.dart:14, tap.dart:212, recognizer.dart:690-691)
constexpr double kPressTimeoutMs = 100.0;
constexpr double kMinFlingVelocity = 50.0;          // gestures/constants.dart:90
constexpr double kMaxFlingVelocity = 8000.0;        // gestures/constants.dart:95
constexpr double kBouncingMinFlingVelocity = kMinFlingVelocity * 2.0; // scroll_physics.dart:777
constexpr double kMinFlingDistance = kTouchSlop;    // scroll_physics.dart:457
constexpr double kDragStartMotionThreshold = 3.5;   // scroll_physics.dart:801
constexpr double kFrictionBase = 0.52;              // scroll_physics.dart:703-706 (normal)
constexpr double kFrictionDrag = 0.135;             // scroll_simulation.dart:53
constexpr double kMaxSpringTransferVelocity = 5000.0; // scroll_simulation.dart:81

// ScrollDecelerationRate (scroll_physics.dart:33-42): normal is iOS's, fast the one of
// BouncingScrollPhysics on macOS (widgets/scroll_configuration.dart:230-232, 249-250)
enum class DecelerationRate { Normal, Fast };
constexpr double kFrictionBaseFast = 0.26;          // scroll_physics.dart:704
constexpr double kConstantDecelerationFast = 1400.0; // scroll_physics.dart:765 (normal: 0)
constexpr double kMaxFlingVelocityFast = kMaxFlingVelocity * 8.0; // scroll_physics.dart:805

// ScrollDragController (scroll_activity.dart:302-319), in ms
constexpr double kMomentumRetainStationaryMs = 20.0;
constexpr double kMomentumRetainVelocityFactor = 0.5;
constexpr double kMotionStoppedMs = 50.0;
constexpr double kBigThresholdBreakDistance = 24.0;

// IOSScrollViewFlingVelocityTracker (velocity_tracker.dart:142, 303)
constexpr int kTrackerSamples = 20;
constexpr double kAssumePointerMoveStoppedMs = 40.0;

// physics/tolerance.dart; ScrollPhysics.toleranceFor (scroll_physics.dart:439-445)
struct Tolerance {
    double distance = 1e-3;
    double time = 1e-3;
    double velocity = 1e-3;
};
Tolerance toleranceFor(double devicePixelRatio);

// physics/friction_simulation.dart:35-165 (constantDeceleration 0 on iOS, 1400 with the fast
// rate)
class FrictionSimulation
{
public:
    FrictionSimulation(double drag, double position, double velocity,
                       double constantDeceleration = 0.0);
    double x(double t) const;
    double dx(double t) const;
    double finalX() const; // friction_simulation.dart:137-142
    double timeAtX(double x) const;
    bool isDone(double t) const { return std::abs(dx(t)) < tolerance.velocity; }
    Tolerance tolerance;

private:
    double m_drag;
    double m_dragLog;
    double m_x;
    double m_v;
    double m_constantDeceleration; // times the sign of the velocity (:50)
    double m_finalTime = kInf; // must be inf while the constructor runs Newton on dx
};

// physics/spring_simulation.dart:40-44
struct SpringDescription {
    double mass;
    double stiffness;
    double damping;
    static SpringDescription withDampingRatio(double mass, double stiffness, double ratio);
};

// SpringSimulation + ScrollSpringSimulation (spring_simulation.dart:219-397)
class ScrollSpringSimulation
{
public:
    ScrollSpringSimulation(const SpringDescription &spring, double start, double end, double velocity);
    double x(double t) const { return isDone(t) ? m_end : m_end + solX(t); }
    double dx(double t) const { return solDx(t); }
    bool isDone(double t) const;
    Tolerance tolerance;

private:
    double solX(double t) const;
    double solDx(double t) const;
    enum class Kind { Critical, Overdamped, Underdamped } m_kind;
    double m_end;
    double m_r = 0, m_r1 = 0, m_r2 = 0, m_w = 0, m_c1 = 0, m_c2 = 0;
};

// widgets/scroll_simulation.dart:18-132
class BouncingScrollSimulation
{
public:
    BouncingScrollSimulation(double position, double velocity, double leading, double trailing,
                             const SpringDescription &spring, const Tolerance &tolerance,
                             double constantDeceleration = 0.0);
    double x(double t) const;
    double dx(double t) const;
    bool isDone(double t) const;
    bool inSpring(double t) const { return t > m_springTime; }
    double springTime() const { return m_springTime; }

private:
    // picks the friction or the spring part for time t and the time offset to use
    template<typename F> auto pick(double t, F &&f) const;
    Tolerance m_tolerance;
    std::optional<FrictionSimulation> m_friction;
    std::optional<ScrollSpringSimulation> m_spring;
    double m_springTime = kInf;
};

extern const SpringDescription kDefaultSpring; // scroll_physics.dart:411-415: 0.5, 100, ratio 1.1
extern const SpringDescription kFastSpring;    // scroll_physics.dart:810-813: 0.3, 75, ratio 1.3

inline bool outOfRange(double pixels, double min, double max) { return pixels < min || pixels > max; }

// BouncingScrollPhysics.applyPhysicsToUserOffset (scroll_physics.dart:701-748)
double applyPhysicsToUserOffset(double pixels, double min, double max, double viewport,
                                double offset, DecelerationRate rate = DecelerationRate::Normal);
// BouncingScrollPhysics.carriedMomentum (scroll_physics.dart:793-796)
double carriedMomentum(double existingVelocity);
// BouncingScrollPhysics.createBallisticSimulation (scroll_physics.dart:754-771);
// empty when Flutter would go idle
std::optional<BouncingScrollSimulation>
createBallisticSimulation(double pixels, double min, double max, double velocity,
                          double devicePixelRatio,
                          DecelerationRate rate = DecelerationRate::Normal);

// ScrollDragController.update/end (scroll_activity.dart:334-442): start threshold and
// carried momentum. Timestamps in ms. startThreshold false: physics without a
// dragStartDistanceMotionThreshold (ClampingScrollPhysics), every delta passes.
class ScrollDragController
{
public:
    ScrollDragController(double startTimestamp, double carriedVelocity, bool startThreshold = true);
    // finger delta of one move event -> offset to hand to applyPhysicsToUserOffset (0 = none)
    double update(double offset, double timestamp);
    // fling velocity in scroll direction (pixels grow) -> velocity for goBallistic
    double endVelocity(double velocity) const;

private:
    double m_carried;
    bool m_retainMomentum;
    double m_lastNonStationary;
    bool m_startThreshold;
    std::optional<double> m_offsetSinceLastStop; // empty = threshold already broken
};

// IOSScrollViewFlingVelocityTracker (velocity_tracker.dart:295-397), both axes; with other
// weights MacOSScrollViewFlingVelocityTracker (:416-470)
struct VelocityEstimate {
    double vx = 0, vy = 0;           // lp/s, finger direction
    double offsetX = 0, offsetY = 0; // newest minus oldest sample
};

class IOSVelocityTracker
{
public:
    // of the velocities between the samples, from the oldest pair of the last four samples
    // to the newest
    struct Weights {
        double oldest, middle, newest;
    };
    static constexpr Weights kIOSWeights { 0.6, 0.35, 0.05 }; // velocity_tracker.dart:366-369

    explicit IOSVelocityTracker(Weights weights = kIOSWeights) : m_weights(weights) {}
    void reset();
    void addPosition(double timestampMs, double x, double y);
    // nowMs stands in for Flutter's stopwatch since the last sample (the 40 ms rule)
    VelocityEstimate estimate(double nowMs) const;
    bool empty() const { return m_count == 0; }
    double lastTimestamp() const { return m_samples[m_index].t; }

private:
    struct Sample { double t, x, y; };
    void velocityAt(int k, double &vx, double &vy) const;
    Weights m_weights;
    std::array<Sample, kTrackerSamples> m_samples {};
    int m_index = 0;
    int m_count = 0;
};

// The tracker of a Scrollable on macOS (widgets/scroll_configuration.dart:217-218): the iOS
// rule with other weights (velocity_tracker.dart:416-440)
class MacOSVelocityTracker : public IOSVelocityTracker
{
public:
    static constexpr Weights kMacOSWeights { 0.15, 0.65, 0.2 }; // velocity_tracker.dart:436-439
    MacOSVelocityTracker() : IOSVelocityTracker(kMacOSWeights) {}
};

// VerticalDragGestureRecognizer.isFlingGesture/considerFling (monodrag.dart:942-962):
// primary (vertical) finger velocity, 0 if not a fling, else clamped. minFlingVelocity and
// maxFlingVelocity are the physics' (Bouncing 100, Clamping 50; the fast rate 64000, else
// 8000, widgets/scrollable.dart:799-801); the distance is the same for all.
double verticalFlingVelocity(const VelocityEstimate &estimate,
                             double minFlingVelocity = kBouncingMinFlingVelocity,
                             double maxFlingVelocity = kMaxFlingVelocity);

// ---------------------------------------------------------------- Android
//
// What a Scrollable does on TargetPlatform.android in a MaterialApp with Material 3
// (widgets/scroll_configuration.dart:216-256, material/app.dart:869-901):
// ClampingScrollPhysics, the plain VelocityTracker and a StretchingOverscrollIndicator.
// See docs/flutter-reference.md, sections 10 to 16.

constexpr double kClampingFriction = 0.015;              // scroll_simulation.dart:169
constexpr double kClampingInflexion = 0.35;              // scroll_simulation.dart:204
constexpr double kPrecisionErrorTolerance = 1e-10;       // foundation/constants.dart:71

// _StretchController (overscroll_indicator.dart:869-914)
constexpr double kStretchIntensity = 0.016;
constexpr double kStretchFlingVelocityFriction = 1.0 / 6000;
constexpr double kStretchAbsorbImpactVelocityFriction = 1.0 / 3000;
constexpr double kStretchMaxFlingVelocity = 0.5;
constexpr double kStretchMaxAbsorbImpactVelocity = 1.25;
constexpr double kStretchNaturalFrequency = 24.657;
constexpr double kStretchDampingRatio = 0.98;
constexpr double kStretchTimeCorrectionFactor = 0.8;

// widgets/scroll_simulation.dart:164-266: Android's fling, made ballistic
class ClampingScrollSimulation
{
public:
    ClampingScrollSimulation(double position, double velocity);
    double x(double t) const;
    double dx(double t) const;
    bool isDone(double t) const { return t >= m_duration; }
    double duration() const { return m_duration; }
    double distance() const { return m_distance; }

private:
    double m_position;
    double m_velocity;
    double m_duration;
    double m_distance;
};

// The simulation of a ballistic scroll activity, whichever physics made it
class BallisticSimulation
{
public:
    BallisticSimulation(const BouncingScrollSimulation &sim) : m_sim(sim) {}
    BallisticSimulation(const ClampingScrollSimulation &sim) : m_sim(sim) {}
    BallisticSimulation(const ScrollSpringSimulation &sim) : m_sim(sim) {}
    double x(double t) const { return std::visit([t](const auto &s) { return s.x(t); }, m_sim); }
    double dx(double t) const { return std::visit([t](const auto &s) { return s.dx(t); }, m_sim); }
    bool isDone(double t) const
    {
        return std::visit([t](const auto &s) { return s.isDone(t); }, m_sim);
    }

private:
    std::variant<BouncingScrollSimulation, ClampingScrollSimulation, ScrollSpringSimulation> m_sim;
};

// ClampingScrollPhysics.applyBoundaryConditions (scroll_physics.dart:847-889): the part of
// a move from `pixels` to `value` that the edges do not let through (the overscroll)
double clampingBoundaryConditions(double pixels, double min, double max, double value);
// ClampingScrollPhysics.createBallisticSimulation (scroll_physics.dart:892-925); empty when
// Flutter would go idle
std::optional<BallisticSimulation> createClampingBallisticSimulation(double pixels, double min,
                                                                     double max, double velocity,
                                                                     double devicePixelRatio);

// VelocityTracker (gestures/velocity_tracker.dart:138-256) with LeastSquaresSolver
// (gestures/lsq_solver.dart:106-201): quadratic fit over at most 100 ms, stops at a gap
// over 40 ms, needs 3 samples. The tracker of a Scrollable on Android.
class VelocityTracker
{
public:
    void reset();
    void addPosition(double timestampMs, double x, double y);
    // nowMs stands in for Flutter's stopwatch since the last sample (the 40 ms rule)
    VelocityEstimate estimate(double nowMs) const;

private:
    struct Sample { double t, x, y; };
    std::array<std::optional<Sample>, kTrackerSamples> m_samples {};
    int m_index = 0;
};

// _StretchController with the notification handling of
// _StretchingOverscrollIndicatorState (overscroll_indicator.dart:708-1029): how far the
// content is stretched when a drag or a fling runs into an edge, and how that recedes.
// The three notification functions take what Flutter's ScrollNotifications carry.
class StretchController
{
public:
    // -1..1, negative when the content is pulled away from the leading (top) edge. Drawn
    // with stretchStrength = -overscroll (overscroll_indicator.dart:808).
    double overscroll() const { return m_overscroll; }
    bool animating() const { return m_sim.has_value(); }
    // grows with every animation started: each has its own ticker, so its own time zero
    int animationSerial() const { return m_serial; }

    // OverscrollNotification: `overscroll` lp did not go into the position; velocity is the
    // fling's (0 for a drag), viewport the viewportDimension
    void overscrolled(double overscroll, double velocity, bool drag, double viewport);
    // ScrollUpdateNotification: the position moved
    void scrollUpdated();
    // ScrollEndNotification; fingerVelocity is the velocity of a drag's end, else 0
    void scrollEnded(double fingerVelocity);
    // one frame of the running animation; t in s since its first frame
    void tick(double t);

private:
    void setOverscroll(double value);
    void animate(double velocity);
    void absorbImpact(double velocity);
    void scrollEnd(double velocity);
    void pull(double normalizedOverscroll);

    double m_overscroll = 0.0;      // _overscrollNotifier.value
    double m_totalOverscroll = 0.0; // of the indicator's state, lp
    double m_interrupted = 0.0;     // _interruptedOverscroll
    double m_value = 0.0;           // _controller.value
    std::optional<ScrollSpringSimulation> m_sim;
    int m_serial = 0;
};

// StretchEffect without shader filters (widgets/stretch_effect.dart:73-110): the scale
// along the scroll axis for a StretchController's overscroll, around the leading edge of
// the viewport (fromLeadingEdge) or the trailing one
struct StretchScale {
    double scale = 1.0;
    bool fromLeadingEdge = false;
};
StretchScale stretchScale(double overscroll);

} // namespace flutter
