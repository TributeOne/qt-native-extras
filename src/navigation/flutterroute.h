// SPDX-License-Identifier: BSD-3-Clause
// Derived from Flutter (https://github.com/flutter/flutter): a C++ port of the behavior,
// constants and formulas of Flutter 3.41.7's CupertinoPageRoute: curves, AnimationController
// and the back swipe's release decision; and of its MaterialPageRoute on Android: the
// FadeForwards page transition and the predictive back transition.
// Copyright 2014 The Flutter Authors. All rights reserved. Used under the BSD 3-Clause
// License, see THIRD_PARTY_NOTICES.md. The Qt integration and all changes are part of this
// project (BSD-3-Clause, see LICENSE).

#pragma once

#include "flutterphysics.h"

#include <array>
#include <functional>
#include <optional>

// Port of Flutter 3.41.7's Cupertino page transition pieces (docs/flutter-reference.md section 6,
// tools/flutter_ref.py): the curves with Flutter's cubic bisection, AnimationController
// with its interpolation simulation, the least-squares velocity tracker of the back swipe's
// HorizontalDragGestureRecognizer and the back swipe's release decision. And of its Android
// page transition (docs/flutter-reference.md section 17): what MaterialPageRoute draws for
// a push, a pop and the system's back gesture. No Qt in here;
// PageNavigator (pagenavigator.cpp) builds the page stack on top of it.
// Units: controller values 0..1, durations in microseconds like Dart's Duration, times in
// seconds for simulations and milliseconds for touch timestamps.
namespace flutter {

// animation/curves.dart: Cubic (bisection, error bound 0.001, :365-421), ThreePointCubic
// (:444-500), FlippedCurve (:1230-1240) and the constants (:1500-1630)
enum class Curve {
    Linear,
    Ease,                            // Cubic(0.25, 0.1, 0.25, 1.0)
    EaseInToLinear,                  // Cubic(0.67, 0.03, 0.65, 0.09)
    LinearToEaseOut,                 // Cubic(0.35, 0.91, 0.33, 0.97)
    FastEaseInToSlowEaseOut,         // ThreePointCubic, midpoint (0.198, 0.541)
    FastEaseInToSlowEaseOutFlipped,  // its .flipped
    EaseOut,                         // Cubic(0.0, 0.0, 0.58, 1.0), :1623
    EaseInOutCubicEmphasized,        // ThreePointCubic, midpoint (0.166666, 0.4), :1772-1778
};
// Curve.transform: 0 and 1 map to themselves
double transform(Curve curve, double t);

// cupertino/route.dart and widgets/routes.dart
constexpr double kTransitionDurationUs = 500000;    // CupertinoRouteTransitionMixin.kTransitionDuration, route.dart:155
constexpr double kDroppedSwipeDurationUs = 350000;  // _kDroppedSwipePageAnimationDuration, route.dart:35
constexpr double kBackGestureWidth = 20.0;          // _kBackGestureWidth, route.dart:31
constexpr double kBackMinFlingVelocity = 1.0;       // _kMinFlingVelocity (widths per second), route.dart:32
constexpr double kBarrierAlpha = 0x18 / 255.0;      // _kCupertinoPageTransitionBarrierColor, route.dart:48
constexpr double kShadowAlpha = 0x04 / 255.0;       // _CupertinoEdgeShadowDecoration, route.dart:925
constexpr double kShadowWidthFraction = 0.05;       // _CupertinoEdgeShadowPainter, route.dart:1066
constexpr double kParallax = -1.0 / 3.0;            // _kMiddleLeftTween, route.dart:68-71

enum class AnimationStatus { Dismissed, Forward, Reverse, Completed };
inline bool isAnimating(AnimationStatus s) { return s == AnimationStatus::Forward || s == AnimationStatus::Reverse; }

// AnimationController with lowerBound 0 and upperBound 1 (animation/animation_controller.dart),
// driven by tick(elapsed since the ticker's first frame). One status listener.
class AnimationController
{
public:
    double value() const { return m_value; }
    AnimationStatus status() const { return m_status; }
    bool isAnimating() const { return m_sim.has_value(); }
    // bumped on every _startSimulation, i.e. every time the ticker (re)starts
    int simulationSerial() const { return m_serial; }

    void forward();                                            // :470-485
    // from: the value is set first (and its status reported), as reverse(from:) does
    void reverse(std::optional<double> from = std::nullopt);   // :501-522
    void animateTo(double target, double durationUs, Curve curve);   // :586-601
    void animateBack(double target, double durationUs, Curve curve); // :620-638
    void setValue(double value);                               // :372-377 (stops)
    void stop();
    void tick(double elapsedSeconds);                          // _tick, :941-955

    double durationUs = kTransitionDurationUs;
    double reverseDurationUs = kTransitionDurationUs;
    std::function<void(AnimationStatus)> onStatusChanged;

private:
    // _InterpolationSimulation (:973-1000)
    struct Simulation {
        double begin, end, durationS;
        Curve curve;
        double x(double t) const;
        bool isDone(double t) const { return t > durationS; }
    };
    void animateToInternal(double target, std::optional<double> durationUs, Curve curve); // :640-684
    void internalSetValue(double value);                       // :410-422
    void checkStatusChanged();

    double m_value = 0.0;
    AnimationStatus m_status = AnimationStatus::Dismissed;
    AnimationStatus m_lastReported = AnimationStatus::Dismissed;
    bool m_forward = true; // _direction
    std::optional<Simulation> m_sim;
    int m_serial = 0;
};

// CurvedAnimation's _curveDirection (animation/animations.dart:419-425): the direction is
// kept from the start of a run until the parent reaches either end
inline std::optional<AnimationStatus> latchCurveDirection(std::optional<AnimationStatus> latch, AnimationStatus status)
{
    if (!isAnimating(status))
        return std::nullopt;
    return latch ? latch : std::optional<AnimationStatus>(status);
}

// VelocityTracker (gestures/velocity_tracker.dart:138-246) with LeastSquaresSolver
// (gestures/lsq_solver.dart:106-201): quadratic fit over at most 100 ms, stops at a gap
// over 40 ms, needs 3 samples. Used by the back swipe (HorizontalDragGestureRecognizer).
class LsqVelocityTracker
{
public:
    void reset();
    void addPosition(double timestampMs, double x, double y);
    // nowMs stands in for the stopwatch since the last sample (the 40 ms rule)
    VelocityEstimate estimate(double nowMs) const;

private:
    struct Sample { double t, x, y; };
    std::array<std::optional<Sample>, 20> m_samples {};
    int m_index = 0;
};

// HorizontalDragGestureRecognizer.isFlingGesture/considerFling (monodrag.dart:1006-1019):
// |vx| > 50 and |offset.dx| > 18, then clamped to +-8000; else 0
double horizontalFlingVelocity(const VelocityEstimate &estimate);

// _CupertinoBackGestureController.dragEnd (route.dart:851-882): true = animate forward,
// the page stays; false = pop. velocity in widths per second, positive = to the right.
bool backGestureAnimateForward(bool isCurrent, bool isActive, double velocity, double value);

// ---------------------------------------------------------------- Android page transition
// MaterialPageRoute on TargetPlatform.android: PredictiveBackPageTransitionsBuilder
// (material/page_transitions_theme.dart:808), which draws FadeForwardsPageTransitionsBuilder's
// transition for a push and a pop and _PredictiveBackSharedElementPageTransition while the
// system's back gesture runs (material/predictive_back_page_transitions_builder.dart:74-92).

// FadeForwardsPageTransitionsBuilder.kTransitionMilliseconds, page_transitions_theme.dart:470
constexpr double kFadeForwardsDurationUs = 450000;
constexpr double kFadeForwardsShift = 0.25; // of the width, :382, :389, :491, :496
constexpr double kFadeInEnd = 0.75;         // _fadeInTransition's Interval, :504
constexpr double kFadeOutEnd = 0.25;        // _fadeOutTransition's Interval, :510
// _PredictiveBackSharedElementPageTransitionState, predictive_back_...dart:342-365
constexpr double kPredictiveMinScale = 0.90;
constexpr double kPredictiveDivisionFactor = 20.0;
constexpr double kPredictiveMargin = 8.0;
constexpr double kPredictiveYPositionFactor = 0.1;
constexpr double kPredictiveCommitEnd = 400.0 / 450.0; // _kCommitInterval's end
constexpr double kPredictiveBorderRadius = 32.0;

// Interval(0.0, end, curve: curve).transform (animation/curves.dart:158-187)
double interval(double end, Curve curve, double t);

// What a transition does to a page: Transform.scale about the page's centre around
// Transform.translate by (dx, dy), the opacity of the whole page and the radius of its
// rounded clip (in the page's own, unscaled coordinates).
struct PagePlacement
{
    double dx = 0.0;
    double dy = 0.0;
    double scale = 1.0;
    double opacity = 1.0;
    double radius = 0.0;
};

// _FadeForwardsPageTransition on the route's own animation (page_transitions_theme.dart:
// 392-424). leaving: DualTransitionBuilder's effective status is reverse or completed, else
// dismissed or forward (the page enters). dx as a fraction of the width.
PagePlacement fadeForwardsPrimary(double value, bool leaving);
// FadeForwardsPageTransitionsBuilder._delegatedTransition on the animation of the route
// above (:512-553). returning: that animation's effective status is reverse or completed
// (this page comes back, or is covered), else dismissed or forward (it is being covered).
PagePlacement fadeForwardsSecondary(double value, bool returning);

// _getYShiftPosition (predictive_back_...dart:406-420). touchDy: the touch's y minus its y
// at the start of the gesture, as the platform reports them.
double predictiveBackYShift(double touchDy, double screenHeight);
// _PredictiveBackSharedElementPageTransition before the commit (:422-457, :505-533): value
// is the route's controller value, 1 - the gesture's progress.
PagePlacement predictiveBackGesture(double value, double yShift, bool fromRightEdge,
                                    double screenWidth);
// ... and after it, when the controller runs from 1 to 0 (widgets/routes.dart:600-606).
// lastBounce, lastDx, lastDy: 1 - the controller value and the translation the gesture
// showed last.
PagePlacement predictiveBackCommit(double value, double lastBounce, double lastDx, double lastDy,
                                   double screenHeight);

} // namespace flutter
