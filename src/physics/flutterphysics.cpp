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

#include "flutterphysics.h"

#include <algorithm>
#include <vector>

namespace flutter {

namespace {

// Dart's math.pow(math.e, x), kept as pow for the same rounding as the reference
double epow(double x) { return std::pow(M_E, x); }

// friction_simulation.dart:15-27
template<typename F, typename DF>
double newton(double initial, double target, F &&f, DF &&df, int iterations)
{
    double guess = initial;
    for (int i = 0; i < iterations; ++i)
        guess = guess - (f(guess) - target) / df(guess);
    return guess;
}

// physics/utils.dart nearZero
bool nearZero(double a, double epsilon) { return (a > -epsilon && a < epsilon) || a == 0.0; }

double sign(double v) { return v > 0 ? 1.0 : v < 0 ? -1.0 : 0.0; }

} // namespace

const SpringDescription kDefaultSpring = SpringDescription::withDampingRatio(0.5, 100.0, 1.1);
const SpringDescription kFastSpring = SpringDescription::withDampingRatio(0.3, 75.0, 1.3);

Tolerance toleranceFor(double devicePixelRatio)
{
    Tolerance t;
    t.velocity = 1.0 / (0.050 * devicePixelRatio);
    t.distance = 1.0 / devicePixelRatio;
    return t;
}

// ---------------------------------------------------------------- FrictionSimulation

FrictionSimulation::FrictionSimulation(double drag, double position, double velocity,
                                       double constantDeceleration)
    : m_drag(drag),
      m_dragLog(std::log(drag)),
      m_x(position),
      m_v(velocity),
      m_constantDeceleration(constantDeceleration * sign(velocity))
{
    // without constant deceleration dx has no zero, so every step adds 1/|ln drag|
    // and _finalTime ends at 4.99381 s; with it, _finalTime is where dx reaches 0
    // (friction_simulation.dart:51-57)
    m_finalTime = newton(0.0, 0.0, [this](double t) { return dx(t); },
                         [this](double t) {
                             return m_v * std::pow(m_drag, t) * m_dragLog - m_constantDeceleration;
                         },
                         10);
}

double FrictionSimulation::x(double t) const // :118-126
{
    if (t > m_finalTime)
        return finalX();
    return m_x + m_v * std::pow(m_drag, t) / m_dragLog - m_v / m_dragLog
            - ((m_constantDeceleration / 2) * t * t);
}

double FrictionSimulation::dx(double t) const // :129-134
{
    if (t > m_finalTime)
        return 0.0;
    return m_v * std::pow(m_drag, t) - m_constantDeceleration * t;
}

double FrictionSimulation::finalX() const
{
    if (m_constantDeceleration == 0)
        return m_x - m_v / m_dragLog;
    return x(m_finalTime);
}

double FrictionSimulation::timeAtX(double x) const
{
    if (x == m_x)
        return 0.0;
    const double fx = finalX();
    if (m_v == 0.0 || (m_v > 0 ? (x < m_x || x > fx) : (x > m_x || x < fx)))
        return kInf;
    return newton(0.0, x, [this](double t) { return this->x(t); },
                  [this](double t) { return dx(t); }, 10);
}

// ---------------------------------------------------------------- springs

SpringDescription SpringDescription::withDampingRatio(double mass, double stiffness, double ratio)
{
    return { mass, stiffness, ratio * 2.0 * std::sqrt(mass * stiffness) };
}

ScrollSpringSimulation::ScrollSpringSimulation(const SpringDescription &s, double start, double end,
                                               double velocity)
    : m_end(end)
{
    const double distance = start - end;
    const double cmk = s.damping * s.damping - 4 * s.mass * s.stiffness;
    if (cmk > 0.0) { // spring_simulation.dart:330-360
        m_kind = Kind::Overdamped;
        m_r1 = (-s.damping - std::sqrt(cmk)) / (2.0 * s.mass);
        m_r2 = (-s.damping + std::sqrt(cmk)) / (2.0 * s.mass);
        m_c2 = (velocity - m_r1 * distance) / (m_r2 - m_r1);
        m_c1 = distance - m_c2;
    } else if (cmk < 0.0) { // :362-397
        m_kind = Kind::Underdamped;
        m_w = std::sqrt(4.0 * s.mass * s.stiffness - s.damping * s.damping) / (2.0 * s.mass);
        m_r = -(s.damping / 2.0 / s.mass);
        m_c1 = distance;
        m_c2 = (velocity - m_r * distance) / m_w;
    } else { // :303-328
        m_kind = Kind::Critical;
        m_r = -s.damping / (2.0 * s.mass);
        m_c1 = distance;
        m_c2 = velocity - m_r * distance;
    }
}

double ScrollSpringSimulation::solX(double t) const
{
    switch (m_kind) {
    case Kind::Overdamped:
        return m_c1 * epow(m_r1 * t) + m_c2 * epow(m_r2 * t);
    case Kind::Underdamped:
        return epow(m_r * t) * (m_c1 * std::cos(m_w * t) + m_c2 * std::sin(m_w * t));
    case Kind::Critical:
        break;
    }
    return (m_c1 + m_c2 * t) * epow(m_r * t);
}

double ScrollSpringSimulation::solDx(double t) const
{
    switch (m_kind) {
    case Kind::Overdamped:
        return m_c1 * m_r1 * epow(m_r1 * t) + m_c2 * m_r2 * epow(m_r2 * t);
    case Kind::Underdamped: {
        const double p = epow(m_r * t), c = std::cos(m_w * t), s = std::sin(m_w * t);
        return p * (m_c2 * m_w * c - m_c1 * m_w * s) + m_r * p * (m_c2 * s + m_c1 * c);
    }
    case Kind::Critical:
        break;
    }
    const double p = epow(m_r * t);
    return m_r * (m_c1 + m_c2 * t) * p + m_c2 * p;
}

bool ScrollSpringSimulation::isDone(double t) const
{
    return nearZero(solX(t), tolerance.distance) && nearZero(solDx(t), tolerance.velocity);
}

// ---------------------------------------------------------------- BouncingScrollSimulation

BouncingScrollSimulation::BouncingScrollSimulation(double position, double velocity, double leading,
                                                   double trailing, const SpringDescription &spring,
                                                   const Tolerance &tolerance,
                                                   double constantDeceleration)
    : m_tolerance(tolerance)
{
    if (position < leading) {
        m_spring.emplace(spring, position, leading, velocity);
        m_springTime = -kInf;
    } else if (position > trailing) {
        m_spring.emplace(spring, position, trailing, velocity);
        m_springTime = -kInf;
    } else {
        m_friction.emplace(kFrictionDrag, position, velocity, constantDeceleration);
        const double fx = m_friction->finalX();
        if (velocity > 0.0 && fx > trailing) {
            m_springTime = m_friction->timeAtX(trailing);
            const double v = std::min(m_friction->dx(m_springTime), kMaxSpringTransferVelocity);
            m_spring.emplace(spring, trailing, trailing, v);
        } else if (velocity < 0.0 && fx < leading) {
            m_springTime = m_friction->timeAtX(leading);
            // math.min(dx, 5000): a negative dx is not limited (scroll_simulation.dart:70)
            const double v = std::min(m_friction->dx(m_springTime), kMaxSpringTransferVelocity);
            m_spring.emplace(spring, leading, leading, v);
        } else {
            m_springTime = kInf;
        }
    }
    // the ballistic's tolerance goes to both parts (scroll_simulation.dart:116)
    if (m_friction)
        m_friction->tolerance = m_tolerance;
    if (m_spring)
        m_spring->tolerance = m_tolerance;
}

template<typename F> auto BouncingScrollSimulation::pick(double t, F &&f) const
{
    if (t > m_springTime)
        return f(*m_spring, t - (std::isfinite(m_springTime) ? m_springTime : 0.0));
    return f(*m_friction, t);
}

double BouncingScrollSimulation::x(double t) const
{
    return pick(t, [](const auto &sim, double tt) { return sim.x(tt); });
}

double BouncingScrollSimulation::dx(double t) const
{
    return pick(t, [](const auto &sim, double tt) { return sim.dx(tt); });
}

bool BouncingScrollSimulation::isDone(double t) const
{
    return pick(t, [](const auto &sim, double tt) { return sim.isDone(tt); });
}

// ---------------------------------------------------------------- BouncingScrollPhysics

namespace {

// scroll_physics.dart:701-707
double frictionFactor(double overscrollFraction, DecelerationRate rate)
{
    return std::pow(1 - overscrollFraction, 2)
            * (rate == DecelerationRate::Fast ? kFrictionBaseFast : kFrictionBase);
}

double applyFriction(double extentOutside, double absDelta, double gamma) // :736-748
{
    double total = 0.0;
    if (extentOutside > 0) {
        const double deltaToLimit = extentOutside / gamma;
        if (absDelta < deltaToLimit)
            return absDelta * gamma;
        total += extentOutside;
        absDelta -= deltaToLimit;
    }
    return total + absDelta;
}

} // namespace

double applyPhysicsToUserOffset(double pixels, double min, double max, double viewport,
                                double offset, DecelerationRate rate)
{
    if (!outOfRange(pixels, min, max))
        return offset;
    const double pastStart = std::max(min - pixels, 0.0);
    const double pastEnd = std::max(pixels - max, 0.0);
    const double past = std::max(pastStart, pastEnd);
    const bool easing = (pastStart > 0.0 && offset < 0.0) || (pastEnd > 0.0 && offset > 0.0);
    const double friction = easing ? frictionFactor((past - std::abs(offset)) / viewport, rate)
                                   : frictionFactor(past / viewport, rate);
    // the fast rate eases back without friction (:730-732)
    if (easing && rate == DecelerationRate::Fast)
        return std::copysign(1.0, offset) * std::abs(offset);
    return std::copysign(1.0, offset) * applyFriction(past, std::abs(offset), friction);
}

double carriedMomentum(double existingVelocity)
{
    if (existingVelocity == 0)
        return 0.0;
    return std::copysign(std::min(0.000816 * std::pow(std::abs(existingVelocity), 1.967), 40000.0),
                         existingVelocity);
}

std::optional<BouncingScrollSimulation>
createBallisticSimulation(double pixels, double min, double max, double velocity,
                          double devicePixelRatio, DecelerationRate rate)
{
    const Tolerance tolerance = toleranceFor(devicePixelRatio);
    if (std::abs(velocity) >= tolerance.velocity || outOfRange(pixels, min, max)) {
        // the fast rate's spring and constant deceleration (:765, 810-813)
        const bool fast = rate == DecelerationRate::Fast;
        return BouncingScrollSimulation(pixels, velocity, min, max,
                                        fast ? kFastSpring : kDefaultSpring, tolerance,
                                        fast ? kConstantDecelerationFast : 0.0);
    }
    return std::nullopt;
}

// ---------------------------------------------------------------- ScrollDragController

ScrollDragController::ScrollDragController(double startTimestamp, double carriedVelocity,
                                           bool startThreshold)
    : m_carried(carriedVelocity),
      m_retainMomentum(carriedVelocity != 0.0),
      m_lastNonStationary(startTimestamp),
      m_startThreshold(startThreshold)
{
    if (startThreshold)
        m_offsetSinceLastStop = 0.0;
}

double ScrollDragController::update(double offset, double timestamp)
{
    if (offset != 0.0)
        m_lastNonStationary = timestamp;
    // _maybeLoseMomentum (:334-342)
    if (m_retainMomentum && offset == 0.0 && timestamp - m_lastNonStationary > kMomentumRetainStationaryMs)
        m_retainMomentum = false;
    // _adjustForScrollStartThreshold (:350-394)
    if (offset == 0.0) {
        if (m_startThreshold && !m_offsetSinceLastStop
            && timestamp - m_lastNonStationary > kMotionStoppedMs)
            m_offsetSinceLastStop = 0.0;
        return 0.0;
    }
    if (!m_offsetSinceLastStop)
        return offset;
    *m_offsetSinceLastStop += offset;
    if (std::abs(*m_offsetSinceLastStop) > kDragStartMotionThreshold) {
        m_offsetSinceLastStop.reset();
        if (std::abs(offset) > kBigThresholdBreakDistance)
            return offset; // a deliberate fling
        return std::copysign(std::min(kDragStartMotionThreshold / 3.0, std::abs(offset)), offset);
    }
    return 0.0;
}

double ScrollDragController::endVelocity(double velocity) const
{
    if (m_retainMomentum && sign(velocity) == sign(m_carried)
        && std::abs(velocity) > std::abs(m_carried) * kMomentumRetainVelocityFactor)
        velocity += m_carried; // after the clamp, so this can exceed 8000
    return velocity;
}

// ---------------------------------------------------------------- velocity tracker

void IOSVelocityTracker::reset()
{
    m_samples = {};
    m_index = 0;
    m_count = 0;
}

void IOSVelocityTracker::addPosition(double timestampMs, double x, double y)
{
    m_index = (m_index + 1) % kTrackerSamples;
    m_samples[m_index] = { timestampMs, x, y };
    m_count = std::min(m_count + 1, kTrackerSamples);
}

// _previousVelocityAt (velocity_tracker.dart:328-345): k = 0 newest pair, -1, -2 older
void IOSVelocityTracker::velocityAt(int k, double &vx, double &vy) const
{
    vx = vy = 0.0;
    // samples older than the buffer holds are null in Flutter
    if (m_count + k - 1 < 1)
        return;
    const int end = ((m_index + k) % kTrackerSamples + kTrackerSamples) % kTrackerSamples;
    const int start = ((m_index + k - 1) % kTrackerSamples + kTrackerSamples) % kTrackerSamples;
    // Flutter keeps Durations in microseconds
    const long long dtUs = std::llround((m_samples[end].t - m_samples[start].t) * 1000.0);
    if (dtUs <= 0)
        return;
    vx = (m_samples[end].x - m_samples[start].x) * 1000 / (dtUs / 1000.0);
    vy = (m_samples[end].y - m_samples[start].y) * 1000 / (dtUs / 1000.0);
}

VelocityEstimate IOSVelocityTracker::estimate(double nowMs) const
{
    VelocityEstimate e;
    if (m_count == 0)
        return e;
    // Stopwatch.elapsedMilliseconds is whole milliseconds (velocity_tracker.dart:350-358)
    if (std::floor(nowMs - m_samples[m_index].t) > kAssumePointerMoveStoppedMs)
        return e;
    double x2, y2, x1, y1, x0, y0;
    velocityAt(-2, x2, y2);
    velocityAt(-1, x1, y1);
    velocityAt(0, x0, y0);
    e.vx = x2 * m_weights.oldest + x1 * m_weights.middle + x0 * m_weights.newest;
    e.vy = y2 * m_weights.oldest + y1 * m_weights.middle + y0 * m_weights.newest;
    const Sample &newest = m_samples[m_index];
    const Sample &oldest = m_samples[(m_index - m_count + 1 + kTrackerSamples) % kTrackerSamples];
    e.offsetX = newest.x - oldest.x;
    e.offsetY = newest.y - oldest.y;
    return e;
}

double verticalFlingVelocity(const VelocityEstimate &e, double minFlingVelocity,
                             double maxFlingVelocity)
{
    if (!(std::abs(e.vy) > minFlingVelocity && std::abs(e.offsetY) > kMinFlingDistance))
        return 0.0;
    return std::clamp(e.vy, -maxFlingVelocity, maxFlingVelocity);
}

// ---------------------------------------------------------------- ClampingScrollSimulation

namespace {

// scroll_simulation.dart:201 (DECELERATION_RATE of Android's OverScroller)
const double kClampingDecelerationRate = std::log(0.78) / std::log(0.9);
// scroll_simulation.dart:208-215: 0.84 times Earth gravity in lp/s^2, multiplied in
// Flutter's order
const double kClampingPhysicalCoeff = 9.80665 * 39.37 * 160.0 * 0.84;

// Dart's clampDouble
double clampDouble(double x, double min, double max)
{
    return x < min ? min : x > max ? max : std::isnan(x) ? max : x;
}

} // namespace

ClampingScrollSimulation::ClampingScrollSimulation(double position, double velocity)
    : m_position(position), m_velocity(velocity)
{
    // _flingDuration (:218-230): Android's duration, shortened so that the same distance
    // is traveled with a deceleration that depends on the velocity only
    const double referenceVelocity
            = kClampingFriction * kClampingPhysicalCoeff / kClampingInflexion;
    const double androidDuration = std::pow(std::abs(velocity) / referenceVelocity,
                                            1 / (kClampingDecelerationRate - 1.0));
    m_duration = kClampingDecelerationRate * kClampingInflexion * androidDuration;
    m_distance = velocity * m_duration / kClampingDecelerationRate; // _flingDistance (:234-248)
}

double ClampingScrollSimulation::x(double time) const
{
    const double t = clampDouble(time / m_duration, 0.0, 1.0);
    return m_position + m_distance * (1.0 - std::pow(1.0 - t, kClampingDecelerationRate));
}

double ClampingScrollSimulation::dx(double time) const
{
    const double t = clampDouble(time / m_duration, 0.0, 1.0);
    return m_velocity * std::pow(1.0 - t, kClampingDecelerationRate - 1.0);
}

// ---------------------------------------------------------------- ClampingScrollPhysics

double clampingBoundaryConditions(double pixels, double min, double max, double value)
{
    if (value < pixels && pixels <= min) // underscroll
        return value - pixels;
    if (max <= pixels && pixels < value) // overscroll
        return value - pixels;
    if (value < min && min < pixels) // hit top edge
        return value - min;
    if (pixels < max && max < value) // hit bottom edge
        return value - max;
    return 0.0;
}

std::optional<BallisticSimulation> createClampingBallisticSimulation(double pixels, double min,
                                                                     double max, double velocity,
                                                                     double devicePixelRatio)
{
    const Tolerance tolerance = toleranceFor(devicePixelRatio);
    if (outOfRange(pixels, min, max)) {
        // only reached after the extents changed; a positive velocity is dropped at either
        // edge (math.min(0.0, velocity), :907)
        ScrollSpringSimulation spring(kDefaultSpring, pixels, pixels > max ? max : min,
                                      std::min(0.0, velocity));
        spring.tolerance = tolerance;
        return BallisticSimulation(spring);
    }
    if (std::abs(velocity) < tolerance.velocity)
        return std::nullopt;
    if (velocity > 0.0 && pixels >= max)
        return std::nullopt;
    if (velocity < 0.0 && pixels <= min)
        return std::nullopt;
    return BallisticSimulation(ClampingScrollSimulation(pixels, velocity));
}

// ---------------------------------------------------------------- VelocityTracker

namespace {

double dot(const std::vector<double> &a, const std::vector<double> &b)
{
    double result = 0.0;
    for (size_t i = 0; i < a.size(); ++i)
        result += a[i] * b[i];
    return result;
}

// LeastSquaresSolver.solve (lsq_solver.dart:106-201), coefficients only
std::optional<std::vector<double>> lsqSolve(const std::vector<double> &x,
                                            const std::vector<double> &y,
                                            const std::vector<double> &w, int degree)
{
    if (degree > int(x.size()))
        return std::nullopt; // not enough data to fit a curve
    const int m = int(x.size());
    const int n = degree + 1;
    // expand the X vector to a matrix A, pre-multiplied by the weights
    std::vector<std::vector<double>> a(n, std::vector<double>(m));
    for (int h = 0; h < m; ++h) {
        a[0][h] = w[h];
        for (int i = 1; i < n; ++i)
            a[i][h] = a[i - 1][h] * x[h];
    }
    // QR decomposition (Gram-Schmidt): Q orthonormal, R upper triangular
    std::vector<std::vector<double>> q(n, std::vector<double>(m));
    std::vector<std::vector<double>> r(n, std::vector<double>(n));
    for (int j = 0; j < n; ++j) {
        q[j] = a[j];
        for (int i = 0; i < j; ++i) {
            const double d = dot(q[j], q[i]);
            for (int h = 0; h < m; ++h)
                q[j][h] -= d * q[i][h];
        }
        const double norm = std::sqrt(dot(q[j], q[j]));
        if (norm < kPrecisionErrorTolerance)
            return std::nullopt; // vectors are linearly dependent or zero
        const double inverseNorm = 1.0 / norm;
        for (int h = 0; h < m; ++h)
            q[j][h] *= inverseNorm;
        for (int i = 0; i < n; ++i)
            r[j][i] = i < j ? 0.0 : dot(q[j], a[i]);
    }
    // solve R B = Qt W Y; Y is pre-multiplied by the weights
    std::vector<double> wy(m);
    for (int h = 0; h < m; ++h)
        wy[h] = y[h] * w[h];
    std::vector<double> coefficients(n);
    for (int i = n - 1; i >= 0; --i) {
        coefficients[i] = dot(q[i], wy);
        for (int j = n - 1; j > i; --j)
            coefficients[i] -= r[i][j] * coefficients[j];
        coefficients[i] /= r[i][i];
    }
    return coefficients;
}

} // namespace

void VelocityTracker::reset()
{
    m_samples = {};
    m_index = 0;
}

void VelocityTracker::addPosition(double timestampMs, double x, double y)
{
    m_index = (m_index + 1) % kTrackerSamples;
    m_samples[m_index] = Sample { timestampMs, x, y };
}

VelocityEstimate VelocityTracker::estimate(double nowMs) const
{
    VelocityEstimate e;
    const std::optional<Sample> &newest = m_samples[m_index];
    if (!newest)
        return e;
    // Stopwatch.elapsedMilliseconds is whole milliseconds; velocity and offset are both
    // zero then (velocity_tracker.dart:181-188)
    if (std::floor(nowMs - newest->t) > kAssumePointerMoveStoppedMs)
        return e;
    // Flutter keeps Durations in microseconds
    const auto us = [](double ms) { return std::llround(ms * 1000.0); };
    std::vector<double> xs, ys, ws, ts;
    Sample previous = *newest;
    Sample oldest = *newest;
    int index = m_index;
    int count = 0;
    // from the newest sample backwards while the samples are one continuous motion
    do {
        const std::optional<Sample> &sample = m_samples[index];
        if (!sample)
            break;
        const double age = double(us(newest->t) - us(sample->t)) / 1000;
        const double delta = double(std::llabs(us(sample->t) - us(previous.t))) / 1000;
        previous = *sample;
        if (age > 100 || delta > kAssumePointerMoveStoppedMs) // _horizonMilliseconds
            break;
        oldest = *sample;
        xs.push_back(sample->x);
        ys.push_back(sample->y);
        ws.push_back(1.0);
        ts.push_back(-age);
        index = (index == 0 ? kTrackerSamples : index) - 1;
        ++count;
    } while (count < kTrackerSamples);
    e.offsetX = newest->x - oldest.x;
    e.offsetY = newest->y - oldest.y;
    if (count >= 3) { // _minSampleSize
        const auto xFit = lsqSolve(ts, xs, ws, 2);
        const auto yFit = lsqSolve(ts, ys, ws, 2);
        if (xFit && yFit) {
            e.vx = (*xFit)[1] * 1000; // per ms -> per s
            e.vy = (*yFit)[1] * 1000;
        }
    }
    return e;
}

// ---------------------------------------------------------------- StretchController

namespace {

// _kStretchSpringDescription (overscroll_indicator.dart:920-932): Android's EdgeEffect
// spring, slowed down by the time correction factor
const SpringDescription kStretchSpring = SpringDescription::withDampingRatio(
        1, kStretchNaturalFrequency * kStretchNaturalFrequency * kStretchTimeCorrectionFactor
                * kStretchTimeCorrectionFactor,
        kStretchDampingRatio);
const double kStretchExponentialScalar = M_E / 0.33; // :869

} // namespace

void StretchController::setOverscroll(double value) // :846-848
{
    m_overscroll = clampDouble(value, -1.0, 1.0);
}

// _createStretchSimulation and animate (:945-952, 991-1006). Flutter runs a SpringSimulation,
// whose x does not snap to the end as ScrollSpringSimulation's does; the one frame where
// that differs is the last, after which the overscroll is set to 0 either way (:998).
void StretchController::animate(double velocity)
{
    m_sim.emplace(kStretchSpring, m_overscroll, 0.0, velocity * kStretchTimeCorrectionFactor);
    m_value = m_overscroll; // the simulation's x(0)
    ++m_serial;
}

void StretchController::absorbImpact(double velocity) // :957-968
{
    if (velocity == 0.0)
        return;
    animate(clampDouble(velocity * kStretchAbsorbImpactVelocityFriction,
                        -kStretchMaxAbsorbImpactVelocity, kStretchMaxAbsorbImpactVelocity));
}

void StretchController::scrollEnd(double velocity) // :971-984
{
    if (velocity == 0.0 && m_overscroll == 0.0)
        return;
    const double scaledVelocity = clampDouble(-(velocity * kStretchFlingVelocityFriction),
                                              -kStretchMaxFlingVelocity, kStretchMaxFlingVelocity);
    if (!m_sim)
        animate(scaledVelocity);
}

void StretchController::pull(double normalizedOverscroll) // :1012-1029
{
    if (m_sim) {
        m_interrupted = m_value;
        m_sim.reset();
    }
    const double absDistance = std::abs(normalizedOverscroll);
    const double linearIntensity = kStretchIntensity * absDistance;
    const double exponentialIntensity
            = kStretchIntensity * (1 - std::exp(-absDistance * kStretchExponentialScalar));
    const double directionSign = sign(normalizedOverscroll);
    // m_interrupted stays in every later pull until an animation runs to its end (:999)
    setOverscroll(directionSign * (linearIntensity + exponentialIntensity) + m_interrupted);
}

// AnimationController._tick and the listener (:993-996); when the simulation is done,
// whenComplete (:997-1002) runs before anything is drawn
void StretchController::tick(double t)
{
    if (!m_sim)
        return;
    m_value = m_sim->x(t);
    setOverscroll(m_value);
    if (m_sim->isDone(t)) {
        setOverscroll(0.0);
        m_interrupted = 0.0;
        m_sim.reset();
    }
}

void StretchController::overscrolled(double overscroll, double velocity, bool drag,
                                     double viewport) // :727-757
{
    m_totalOverscroll += overscroll;
    if (velocity != 0.0)
        absorbImpact(velocity);
    else if (drag)
        pull(clampDouble(m_totalOverscroll / viewport, -1.0, 1.0));
}

void StretchController::scrollUpdated() // :774-777
{
    m_totalOverscroll = 0.0;
    scrollEnd(0.0);
}

void StretchController::scrollEnded(double fingerVelocity) // :758-773
{
    m_totalOverscroll = 0.0;
    scrollEnd(fingerVelocity);
}

StretchScale stretchScale(double overscroll)
{
    const double stretchStrength = -overscroll; // overscroll_indicator.dart:808
    return { 1.0 + std::abs(stretchStrength), stretchStrength > 0 };
}

} // namespace flutter
