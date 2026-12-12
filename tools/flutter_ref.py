#!/usr/bin/env python3
# Derived from Flutter (https://github.com/flutter/flutter), Copyright 2014 The Flutter Authors.
# All rights reserved. Used under the BSD 3-Clause License; see THIRD_PARTY_NOTICES.md.
# The rest of this project is licensed under the BSD 3-Clause License (see LICENSE).
"""Reference port of Flutter's iOS scrolling and page-transition behavior (standard library only).

Flutter 3.41.7 (stable), framework commit cc0734ac716fbb8b90f3f9db8020958b1553afa7
(tag 3.41.7, 2026-04-15), Dart 3.11.5. Source: the Flutter SDK
(flutter/flutter, packages/flutter/lib/src/...).

Ported files (line numbers: see docs/flutter-reference.md):
  widgets/scroll_physics.dart        BouncingScrollPhysics, ScrollPhysics defaults
  widgets/scroll_simulation.dart     BouncingScrollSimulation
  widgets/scroll_activity.dart       ScrollDragController (start threshold, momentum), BallisticScrollActivity
  widgets/scroll_position_with_single_context.dart  applyUserOffset, goBallistic
  physics/friction_simulation.dart   FrictionSimulation (incl. Newton _finalTime)
  physics/spring_simulation.dart     SpringDescription, spring solutions, ScrollSpringSimulation
  physics/tolerance.dart             Tolerance
  gestures/constants.dart            kTouchSlop, kMinFlingVelocity, kMaxFlingVelocity
  gestures/monodrag.dart             isFlingGesture/considerFling (clamping), slop
  gestures/velocity_tracker.dart     IOSScrollViewFlingVelocityTracker, MacOSScrollViewFlingVelocityTracker,
                                     VelocityTracker (LSQ)
  gestures/lsq_solver.dart           LeastSquaresSolver
  cupertino/route.dart               CupertinoPageTransition, back gesture, shadow, barrier color
  animation/curves.dart              Cubic, ThreePointCubic, FlippedCurve, curve constants
  animation/animation_controller.dart _InterpolationSimulation, _tick
  widgets/routes.dart                barrierCurve, modal barrier

Units: logical pixels (lp), seconds internally, output time t_ms in milliseconds.
Scroll sign: pixels grows downward in the content (Flutter convention); finger delta
positive = finger moves down; velocity for fling/release is in scroll direction
(positive = pixels grows = finger moved up).

Cross-checked (2026-10-26) with `flutter test` against the real SDK classes
(BouncingScrollPhysics/-Simulation, ScrollDragController, Curves, velocity trackers,
CupertinoPageRoute push/pop and back swipe in a widget test): max. deviation <= 5e-7 lp
(rounding of the CSV output), same row count / same isDone time.

Android scrolling (the commands clamping-fling, clamping-drag and stretch; the block
"Android scrolling" below) is ported from:
  widgets/scroll_physics.dart        ClampingScrollPhysics
  widgets/scroll_simulation.dart     ClampingScrollSimulation
  widgets/scroll_position.dart       setPixels, beginActivity
  widgets/scroll_activity.dart       BallisticScrollActivity at an edge, the notifications
  widgets/overscroll_indicator.dart  StretchingOverscrollIndicator, _StretchController
  widgets/stretch_effect.dart        StretchEffect (the path without shader filters)
Cross-checked (2026-12-01) with `flutter test` against the real SDK classes and a default
MaterialApp with a ListView in a widget test: positions deviate by at most 1.4e-10 lp, the
stretch by at most 6.4e-17 (docs/flutter-reference.md, section 16.3).

macOS trackpad scrolling (--rate fast of overdrag and fling, the macos_* columns of velocity) uses
BouncingScrollPhysics(decelerationRate: fast) and MacOSScrollViewFlingVelocityTracker, as
widgets/scroll_configuration.dart:217-218, 230-232, 249-250 choose them on macOS; the drag is a
pan-zoom (docs/flutter-reference.md, section 18). Not cross-checked with `flutter test`.

Usage: python3 tools/flutter_ref.py <cmd> [options]   (--help per command)
Output: CSV on stdout (first column t_ms), summary on stderr.
"""

import argparse
import math
import sys

# ---------------------------------------------------------------- Constants
K_TOUCH_SLOP = 18.0                 # gestures/constants.dart:65
K_MIN_FLING_VELOCITY = 50.0         # gestures/constants.dart:90  (lp/s)
K_MAX_FLING_VELOCITY = 8000.0       # gestures/constants.dart:95  (lp/s)
PRECISION_ERROR_TOLERANCE = 1e-10   # foundation/constants.dart:71

# BouncingScrollPhysics (widgets/scroll_physics.dart)
BOUNCING_MIN_FLING_VELOCITY = K_MIN_FLING_VELOCITY * 2.0   # :777 -> 100 lp/s
DRAG_START_MOTION_THRESHOLD = 3.5                           # :801
FRICTION_BASE = {"normal": 0.52, "fast": 0.26}              # :703-706
CONSTANT_DECELERATION = {"normal": 0.0, "fast": 1400.0}     # :764-767
MAX_FLING = {"normal": K_MAX_FLING_VELOCITY, "fast": K_MAX_FLING_VELOCITY * 8.0}  # :804-807

# ScrollDragController (widgets/scroll_activity.dart)
MOMENTUM_RETAIN_STATIONARY_S = 0.020       # :302
MOMENTUM_RETAIN_VELOCITY_FACTOR = 0.5      # :310
MOTION_STOPPED_S = 0.050                   # :315
BIG_THRESHOLD_BREAK_DISTANCE = 24.0        # :319

# BouncingScrollSimulation (widgets/scroll_simulation.dart)
FRICTION_DRAG = 0.135                      # :53
MAX_SPRING_TRANSFER_VELOCITY = 5000.0      # :81

# Cupertino (cupertino/route.dart)
BACK_GESTURE_WIDTH = 20.0                  # :31
BACK_MIN_FLING_VELOCITY = 1.0              # :32  screen widths/s
DROPPED_SWIPE_DURATION_S = 0.350           # :35
TRANSITION_DURATION_S = 0.500              # :155
BARRIER_ALPHA = 0x18 / 255.0               # :48  Color(0x18000000)
SHADOW_ALPHA = 0x04 / 255.0                # :925 Color(0x04000000) -> transparent
PARALLAX = -1.0 / 3.0                      # :70


# ---------------------------------------------------------------- Curves
class Cubic:
    """animation/curves.dart:365-421 (bisection, error bound 0.001)."""
    ERR = 0.001  # :396

    def __init__(self, a, b, c, d):
        self.a, self.b, self.c, self.d = a, b, c, d

    @staticmethod
    def _ev(a, b, m):
        return 3 * a * (1 - m) * (1 - m) * m + 3 * b * (1 - m) * m * m + m * m * m

    def _internal(self, t):
        start, end = 0.0, 1.0
        while True:
            mid = (start + end) / 2
            est = self._ev(self.a, self.c, mid)
            if abs(t - est) < self.ERR:
                return self._ev(self.b, self.d, mid)
            if est < t:
                start = mid
            else:
                end = mid

    def transform(self, t):  # curves.dart:92-97
        if t == 0.0 or t == 1.0:
            return t
        return self._internal(t)


class ThreePointCubic:
    """animation/curves.dart:444-500."""

    def __init__(self, a1, b1, mid, a2, b2):
        self.a1, self.b1, self.mid, self.a2, self.b2 = a1, b1, mid, a2, b2

    def transform(self, t):
        if t == 0.0 or t == 1.0:
            return t
        mx, my = self.mid
        first = t < mx
        sx = mx if first else 1.0 - mx
        sy = my if first else 1.0 - my
        st = (t - (0.0 if first else mx)) / sx
        if first:
            return Cubic(self.a1[0] / sx, self.a1[1] / sy, self.b1[0] / sx, self.b1[1] / sy).transform(st) * sy
        return Cubic((self.a2[0] - mx) / sx, (self.a2[1] - my) / sy,
                     (self.b2[0] - mx) / sx, (self.b2[1] - my) / sy).transform(st) * sy + my


class Flipped:
    """animation/curves.dart:1230-1240."""

    def __init__(self, c):
        self.c = c

    def transform(self, t):
        if t == 0.0 or t == 1.0:
            return t
        return 1.0 - self.c.transform(1.0 - t)


EASE = Cubic(0.25, 0.1, 0.25, 1.0)                       # curves.dart:1513
EASE_IN_TO_LINEAR = Cubic(0.67, 0.03, 0.65, 0.09)        # curves.dart:1527
LINEAR_TO_EASE_OUT = Cubic(0.35, 0.91, 0.33, 0.97)       # curves.dart:1630
FAST_EASE_IN_TO_SLOW_EASE_OUT = ThreePointCubic(         # curves.dart:1500-1506
    (0.056, 0.024), (0.108, 0.3085), (0.198, 0.541), (0.3655, 1.0), (0.5465, 0.989))


# ---------------------------------------------------------------- Physics
class Tolerance:
    def __init__(self, distance=1e-3, time=1e-3, velocity=1e-3):  # tolerance.dart:14-20
        self.distance, self.time, self.velocity = distance, time, velocity


def tolerance_for(dpr):
    """ScrollPhysics.toleranceFor, scroll_physics.dart:439-445."""
    return Tolerance(velocity=1.0 / (0.050 * dpr), distance=1.0 / dpr)


def _newton(initial, target, f, df, iterations):  # friction_simulation.dart:15-27
    g = initial
    for _ in range(iterations):
        g = g - (f(g) - target) / df(g)
    return g


class FrictionSimulation:
    """physics/friction_simulation.dart:35-165."""

    def __init__(self, drag, position, velocity, tolerance=None, constant_deceleration=0.0):
        self.tolerance = tolerance or Tolerance()
        self._drag = drag
        self._drag_log = math.log(drag)
        self._x = position
        self._v = velocity
        sign = (velocity > 0) - (velocity < 0)
        self._cd = constant_deceleration * sign
        self._final_time = math.inf  # must be inf during Newton (lines 97-98)
        self._final_time = _newton(
            0.0, 0.0, self.dx,
            lambda t: self._v * math.pow(self._drag, t) * self._drag_log - self._cd, 10)

    def x(self, t):
        if t > self._final_time:
            return self.final_x
        return (self._x + self._v * math.pow(self._drag, t) / self._drag_log
                - self._v / self._drag_log - (self._cd / 2) * t * t)

    def dx(self, t):
        if t > self._final_time:
            return 0.0
        return self._v * math.pow(self._drag, t) - self._cd * t

    @property
    def final_x(self):
        if self._cd == 0:
            return self._x - self._v / self._drag_log
        return self.x(self._final_time)

    def time_at_x(self, x):
        if x == self._x:
            return 0.0
        fx = self.final_x
        if self._v == 0.0 or ((x < self._x or x > fx) if self._v > 0 else (x > self._x or x < fx)):
            return math.inf
        return _newton(0.0, x, self.x, self.dx, 10)

    def is_done(self, t):
        return abs(self.dx(t)) < self.tolerance.velocity


class SpringDescription:
    def __init__(self, mass, stiffness, damping):
        self.mass, self.stiffness, self.damping = mass, stiffness, damping

    @classmethod
    def with_damping_ratio(cls, mass, stiffness, ratio=1.0):  # spring_simulation.dart:40-44
        return cls(mass, stiffness, ratio * 2.0 * math.sqrt(mass * stiffness))


DEFAULT_SPRING = SpringDescription.with_damping_ratio(0.5, 100.0, 1.1)   # scroll_physics.dart:411-415
FAST_SPRING = SpringDescription.with_damping_ratio(0.3, 75.0, 1.3)       # scroll_physics.dart:813


def _epow(x):
    return math.pow(math.e, x)


class _Critical:  # spring_simulation.dart:303-328
    type = "critical"

    def __init__(self, s, dist, vel):
        self.r = -s.damping / (2.0 * s.mass)
        self.c1 = dist
        self.c2 = vel - self.r * dist

    def x(self, t):
        return (self.c1 + self.c2 * t) * _epow(self.r * t)

    def dx(self, t):
        p = _epow(self.r * t)
        return self.r * (self.c1 + self.c2 * t) * p + self.c2 * p


class _Overdamped:  # spring_simulation.dart:330-360
    type = "overdamped"

    def __init__(self, s, dist, vel):
        cmk = s.damping * s.damping - 4 * s.mass * s.stiffness
        self.r1 = (-s.damping - math.sqrt(cmk)) / (2.0 * s.mass)
        self.r2 = (-s.damping + math.sqrt(cmk)) / (2.0 * s.mass)
        self.c2 = (vel - self.r1 * dist) / (self.r2 - self.r1)
        self.c1 = dist - self.c2

    def x(self, t):
        return self.c1 * _epow(self.r1 * t) + self.c2 * _epow(self.r2 * t)

    def dx(self, t):
        return self.c1 * self.r1 * _epow(self.r1 * t) + self.c2 * self.r2 * _epow(self.r2 * t)


class _Underdamped:  # spring_simulation.dart:362-397
    type = "underdamped"

    def __init__(self, s, dist, vel):
        self.w = math.sqrt(4.0 * s.mass * s.stiffness - s.damping * s.damping) / (2.0 * s.mass)
        self.r = -(s.damping / 2.0 / s.mass)
        self.c1 = dist
        self.c2 = (vel - self.r * dist) / self.w

    def x(self, t):
        return _epow(self.r * t) * (self.c1 * math.cos(self.w * t) + self.c2 * math.sin(self.w * t))

    def dx(self, t):
        p = _epow(self.r * t)
        c, s = math.cos(self.w * t), math.sin(self.w * t)
        return p * (self.c2 * self.w * c - self.c1 * self.w * s) + self.r * p * (self.c2 * s + self.c1 * c)


def _spring_solution(s, dist, vel):  # spring_simulation.dart:286-296
    d = s.damping * s.damping - 4 * s.mass * s.stiffness
    if d > 0.0:
        return _Overdamped(s, dist, vel)
    if d < 0.0:
        return _Underdamped(s, dist, vel)
    return _Critical(s, dist, vel)


def _near_zero(a, eps):  # physics/utils.dart
    return (a > -eps and a < eps) or a == 0.0


class ScrollSpringSimulation:
    """SpringSimulation + ScrollSpringSimulation, spring_simulation.dart:219-281."""

    def __init__(self, spring, start, end, velocity, tolerance=None):
        self.tolerance = tolerance or Tolerance()
        self._end = end
        self._sol = _spring_solution(spring, start - end, velocity)

    def is_done(self, t):
        return (_near_zero(self._sol.x(t), self.tolerance.distance)
                and _near_zero(self._sol.dx(t), self.tolerance.velocity))

    def x(self, t):
        return self._end if self.is_done(t) else self._end + self._sol.x(t)

    def dx(self, t):
        return self._sol.dx(t)


class BouncingScrollSimulation:
    """widgets/scroll_simulation.dart:18-132."""

    def __init__(self, position, velocity, leading, trailing, spring, constant_deceleration=0.0, tolerance=None):
        assert leading <= trailing
        self.tolerance = tolerance or Tolerance()
        self.leading, self.trailing, self.spring = leading, trailing, spring
        self._friction = None
        self.spring_start_velocity = None
        if position < leading:
            self._spring = self._sim(position, velocity, leading)
            self._spring_time = -math.inf
        elif position > trailing:
            self._spring = self._sim(position, velocity, trailing)
            self._spring_time = -math.inf
        else:
            self._friction = FrictionSimulation(FRICTION_DRAG, position, velocity,
                                                constant_deceleration=constant_deceleration)
            fx = self._friction.final_x
            if velocity > 0.0 and fx > trailing:
                self._spring_time = self._friction.time_at_x(trailing)
                v = min(self._friction.dx(self._spring_time), MAX_SPRING_TRANSFER_VELOCITY)
                self.spring_start_velocity = v
                self._spring = self._sim(trailing, v, trailing)
            elif velocity < 0.0 and fx < leading:
                self._spring_time = self._friction.time_at_x(leading)
                # Original: math.min(dx, 5000) -- NO limit for negative dx (line 70)
                v = min(self._friction.dx(self._spring_time), MAX_SPRING_TRANSFER_VELOCITY)
                self.spring_start_velocity = v
                self._spring = self._sim(leading, v, leading)
            else:
                self._spring_time = math.inf
                self._spring = None

    def _sim(self, x, dx, end):
        return ScrollSpringSimulation(self.spring, x, end, dx)

    def _pick(self, t):
        if t > self._spring_time:
            off = self._spring_time if math.isfinite(self._spring_time) else 0.0
            sim = self._spring
        else:
            off = 0.0
            sim = self._friction
        sim.tolerance = self.tolerance
        return sim, off

    def phase(self, t):
        return "spring" if t > self._spring_time else "friction"

    def x(self, t):
        s, o = self._pick(t)
        return s.x(t - o)

    def dx(self, t):
        s, o = self._pick(t)
        return s.dx(t - o)

    def is_done(self, t):
        s, o = self._pick(t)
        return s.is_done(t - o)


def out_of_range(p, lo, hi):
    return p < lo or p > hi


def friction_factor(fraction, rate="normal"):
    """scroll_physics.dart:701-707."""
    return math.pow(1 - fraction, 2) * FRICTION_BASE[rate]


def _apply_friction(extent_outside, abs_delta, gamma):  # scroll_physics.dart:736-748
    total = 0.0
    if extent_outside > 0:
        delta_to_limit = extent_outside / gamma
        if abs_delta < delta_to_limit:
            return abs_delta * gamma
        total += extent_outside
        abs_delta -= delta_to_limit
    return total + abs_delta


def apply_physics_to_user_offset(pixels, lo, hi, viewport, offset, rate="normal"):
    """scroll_physics.dart:709-734. offset = finger delta (positive = finger moves down)."""
    assert offset != 0.0
    if not out_of_range(pixels, lo, hi):
        return offset
    past_start = max(lo - pixels, 0.0)
    past_end = max(pixels - hi, 0.0)
    past = max(past_start, past_end)
    easing = (past_start > 0.0 and offset < 0.0) or (past_end > 0.0 and offset > 0.0)
    fr = friction_factor((past - abs(offset)) / viewport, rate) if easing else friction_factor(past / viewport, rate)
    direction = math.copysign(1.0, offset)
    if easing and rate == "fast":
        return direction * abs(offset)
    return direction * _apply_friction(past, abs(offset), fr)


def carried_momentum(existing_velocity):
    """scroll_physics.dart:793-796."""
    if existing_velocity == 0:
        return 0.0
    return math.copysign(min(0.000816 * math.pow(abs(existing_velocity), 1.967), 40000.0), existing_velocity)


def create_ballistic(pixels, lo, hi, velocity, dpr=3.0, rate="normal"):
    """BouncingScrollPhysics.createBallisticSimulation, scroll_physics.dart:754-771."""
    tol = tolerance_for(dpr)
    if abs(velocity) >= tol.velocity or out_of_range(pixels, lo, hi):
        return BouncingScrollSimulation(
            pixels, velocity, lo, hi, FAST_SPRING if rate == "fast" else DEFAULT_SPRING,
            constant_deceleration=CONSTANT_DECELERATION[rate], tolerance=tol)
    return None


def gesture_fling_velocity(finger_velocity_px_s, finger_offset_px, rate="normal"):
    """Recognizer level (monodrag.dart:942-962) + sign flip (scroll_activity.dart:424).

    finger_velocity: VelocityEstimate.pixelsPerSecond.dy (positive = finger moves down).
    finger_offset:   VelocityEstimate.offset.dy (distance over the tracker's samples).
    Returns: scroll velocity for goBallistic (positive = pixels grows).
    """
    if not (abs(finger_velocity_px_s) > BOUNCING_MIN_FLING_VELOCITY and abs(finger_offset_px) > K_TOUCH_SLOP):
        return 0.0
    mx = MAX_FLING[rate]
    return -max(-mx, min(mx, finger_velocity_px_s))


def run_ballistic(pixels, lo, hi, velocity, dt, dpr=3.0, rate="normal", t_limit=30.0):
    """Emulates BallisticScrollActivity + AnimationController._tick (animation_controller.dart:941-955).

    Returns a list of (t, pixels, velocity, phase). After isDone -> goBallistic(0.0)
    (scroll_activity.dart:637-643), as long as a new simulation is created.
    """
    rows = []
    t_global = 0.0
    sim = create_ballistic(pixels, lo, hi, velocity, dpr, rate)
    if sim is None:
        rows.append((0.0, pixels, 0.0, "idle"))
        return rows, None
    info = sim
    while sim is not None and t_global <= t_limit:
        n = 0
        while True:
            t = n * dt
            p = sim.x(t)
            done = sim.is_done(t)
            rows.append((t_global + t, p, sim.dx(t) if not done else 0.0, sim.phase(t)))
            if done:
                break
            n += 1
            if t_global + t > t_limit:
                break
        t_global += n * dt
        pixels = p
        sim = create_ballistic(pixels, lo, hi, 0.0, dpr, rate)
        if sim is not None:
            rows.pop()  # the same frame is emitted by the new simulation at t=0
    return rows, info


# ---------------------------------------------------------------- Drag controller
class DragController:
    """ScrollDragController.update (scroll_activity.dart:334-416), without axis reversal."""

    def __init__(self, start_ts, threshold=DRAG_START_MOTION_THRESHOLD, carried_velocity=None):
        self.threshold = threshold
        self.carried = carried_velocity
        self.retain = carried_velocity is not None and carried_velocity != 0.0
        self.last_non_stationary = start_ts
        self.since_stop = None if threshold is None else 0.0

    def _maybe_lose_momentum(self, offset, ts):
        if self.retain and offset == 0.0 and (ts is None or ts - self.last_non_stationary > MOMENTUM_RETAIN_STATIONARY_S):
            self.retain = False

    def _adjust(self, offset, ts):
        if ts is None:
            return offset
        if offset == 0.0:
            if self.threshold is not None and self.since_stop is None and ts - self.last_non_stationary > MOTION_STOPPED_S:
                self.since_stop = 0.0
            return 0.0
        if self.since_stop is None:
            return offset
        self.since_stop += offset
        if abs(self.since_stop) > self.threshold:
            self.since_stop = None
            if abs(offset) > BIG_THRESHOLD_BREAK_DISTANCE:
                return offset
            return math.copysign(min(self.threshold / 3.0, abs(offset)), offset)
        return 0.0

    def update(self, offset, ts):
        if offset != 0.0:
            self.last_non_stationary = ts
        self._maybe_lose_momentum(offset, ts)
        return self._adjust(offset, ts)

    def end_velocity(self, scroll_velocity):
        """scroll_activity.dart:430-441 (velocity already in scroll direction)."""
        v = scroll_velocity
        if self.retain:
            same = (v > 0) - (v < 0) == (self.carried > 0) - (self.carried < 0)
            if same and abs(v) > abs(self.carried) * MOMENTUM_RETAIN_VELOCITY_FACTOR:
                v += self.carried
        return v


# ---------------------------------------------------------------- Velocity tracker
IOS_TRACKER_WEIGHTS = (0.6, 0.35, 0.05)     # velocity_tracker.dart:366-369
MACOS_TRACKER_WEIGHTS = (0.15, 0.65, 0.2)   # velocity_tracker.dart:436-439


def ios_velocity_estimate(samples, weights=IOS_TRACKER_WEIGHTS):
    """IOSScrollViewFlingVelocityTracker.getVelocityEstimate, velocity_tracker.dart:295-397.

    samples: list of (t_s, pos) in order; only the last 20 count.
    The caller must apply the 40 ms stopwatch rule (line 350) (wall clock since the last sample).
    weights: of the pairs from old to new (MacOSScrollViewFlingVelocityTracker differs only in them).
    Returns (velocity_px_s, offset_px).
    """
    buf = samples[-20:]

    def vel_at(k):  # k = 0 newest pair, -1, -2 older ones
        e = len(buf) - 1 + k
        s = e - 1
        if s < 0 or e < 0:
            return 0.0
        dt_us = round((buf[e][0] - buf[s][0]) * 1e6)
        return (buf[e][1] - buf[s][1]) * 1000 / (dt_us / 1000) if dt_us > 0 else 0.0

    v = vel_at(-2) * weights[0] + vel_at(-1) * weights[1] + vel_at(0) * weights[2]
    return v, buf[-1][1] - buf[0][1]


def macos_velocity_estimate(samples):
    """MacOSScrollViewFlingVelocityTracker.getVelocityEstimate, velocity_tracker.dart:416-470:
    the iOS rule with the weights 0.15/0.65/0.2. For a trackpad the samples are the pan of the
    pan-zoom events, (0, 0) at the start (monodrag.dart:656-667)."""
    return ios_velocity_estimate(samples, MACOS_TRACKER_WEIGHTS)


def lsq_velocity_estimate(samples):
    """VelocityTracker.getVelocityEstimate (velocity_tracker.dart:171-246) + LeastSquaresSolver (lsq_solver.dart:106-201)."""
    if not samples:
        return None
    buf = samples[-20:]
    newest = buf[-1]
    prev = newest
    xs, ws, ts = [], [], []
    oldest = newest
    for smp in reversed(buf):
        age = round((newest[0] - smp[0]) * 1e6) / 1000.0
        delta = abs(round((smp[0] - prev[0]) * 1e6)) / 1000.0
        prev = smp
        if age > 100 or delta > 40:
            break
        oldest = smp
        xs.append(smp[1])
        ws.append(1.0)
        ts.append(-age)
    if len(xs) >= 3:
        coef = _lsq_solve(ts, xs, ws, 2)
        if coef is not None:
            return coef[1] * 1000.0, newest[1] - oldest[1]
    return 0.0, newest[1] - oldest[1]


def _lsq_solve(x, y, w, degree):
    if degree > len(x):
        return None
    m, n = len(x), degree + 1
    a = [[0.0] * m for _ in range(n)]
    for h in range(m):
        a[0][h] = w[h]
        for i in range(1, n):
            a[i][h] = a[i - 1][h] * x[h]
    q = [[0.0] * m for _ in range(n)]
    r = [[0.0] * n for _ in range(n)]
    dot = lambda u, v: sum(u[k] * v[k] for k in range(m))
    for j in range(n):
        q[j] = a[j][:]
        for i in range(j):
            d = dot(q[j], q[i])
            q[j] = [q[j][h] - d * q[i][h] for h in range(m)]
        norm = math.sqrt(dot(q[j], q[j]))
        if norm < PRECISION_ERROR_TOLERANCE:
            return None
        q[j] = [v / norm for v in q[j]]
        for i in range(n):
            r[j][i] = 0.0 if i < j else dot(q[j], a[i])
    wy = [y[h] * w[h] for h in range(m)]
    c = [0.0] * n
    for i in range(n - 1, -1, -1):
        c[i] = dot(q[i], wy)
        for j in range(n - 1, i, -1):
            c[i] -= r[i][j] * c[j]
        c[i] /= r[i][i]
    return c


# ---------------------------------------------------------------- Android scrolling
# ClampingScrollPhysics, ClampingScrollSimulation and StretchingOverscrollIndicator: what a
# Scrollable does on TargetPlatform.android in a MaterialApp with Material 3 (see
# docs/flutter-reference.md, sections 10-16). Times of the model below are in ms.
CLAMPING_FRICTION = 0.015                                      # widgets/scroll_simulation.dart:169
CLAMPING_DECELERATION_RATE = math.log(0.78) / math.log(0.9)    # :201
CLAMPING_INFLEXION = 0.35                                      # :204
CLAMPING_PHYSICAL_COEFF = 9.80665 * 39.37 * 160.0 * 0.84       # :208-215  (lp/s^2)

# _StretchController (widgets/overscroll_indicator.dart)
STRETCH_EXPONENTIAL_SCALAR = math.e / 0.33                     # :869
STRETCH_INTENSITY = 0.016                                      # :870
STRETCH_FLING_VELOCITY_FRICTION = 1 / 6000                     # :877
STRETCH_ABSORB_IMPACT_VELOCITY_FRICTION = 1 / 3000             # :881
STRETCH_MAX_FLING_VELOCITY = 0.5                               # :885
STRETCH_MAX_ABSORB_IMPACT_VELOCITY = 1.25                      # :889
STRETCH_NATURAL_FREQUENCY = 24.657                             # :895
STRETCH_DAMPING_RATIO = 0.98                                   # :896
STRETCH_TIME_CORRECTION = 0.8                                  # :914
STRETCH_SPRING = SpringDescription.with_damping_ratio(         # :920, 928-932
    1, STRETCH_NATURAL_FREQUENCY * STRETCH_NATURAL_FREQUENCY * STRETCH_TIME_CORRECTION * STRETCH_TIME_CORRECTION,
    STRETCH_DAMPING_RATIO)


def _clamp(v, lo, hi):
    return lo if v < lo else hi if v > hi else v


def _elapsed_s(frame_ms, start_ms):
    """Elapsed time of a Ticker: a Duration, whole microseconds."""
    return math.floor((frame_ms - start_ms) * 1000.0 + 0.5) / 1e6


class ClampingScrollSimulation:
    """widgets/scroll_simulation.dart:164-266."""

    def __init__(self, position, velocity, friction=CLAMPING_FRICTION, tolerance=None):
        self.tolerance = tolerance or Tolerance()
        self.position, self.velocity = position, velocity
        reference_velocity = friction * CLAMPING_PHYSICAL_COEFF / CLAMPING_INFLEXION           # :221
        android_duration = math.pow(abs(velocity) / reference_velocity,
                                    1 / (CLAMPING_DECELERATION_RATE - 1.0))                    # :224-225
        self.duration = CLAMPING_DECELERATION_RATE * CLAMPING_INFLEXION * android_duration     # :229
        self.distance = velocity * self.duration / CLAMPING_DECELERATION_RATE                  # :235

    def x(self, time):   # :251-254
        t = _clamp(time / self.duration, 0.0, 1.0)
        return self.position + self.distance * (1.0 - math.pow(1.0 - t, CLAMPING_DECELERATION_RATE))

    def dx(self, time):  # :257-260
        t = _clamp(time / self.duration, 0.0, 1.0)
        return self.velocity * math.pow(1.0 - t, CLAMPING_DECELERATION_RATE - 1.0)

    def is_done(self, time):  # :263-265
        return time >= self.duration


def clamping_apply_boundary_conditions(pixels, lo, hi, value):
    """ClampingScrollPhysics.applyBoundaryConditions, scroll_physics.dart:847-889.

    value: the proposed new pixels. Returns the part of the change that is not applied."""
    if value < pixels and pixels <= lo:     # underscroll
        return value - pixels
    if hi <= pixels and pixels < value:     # overscroll
        return value - pixels
    if value < lo and lo < pixels:          # hit top edge
        return value - lo
    if pixels < hi and hi < value:          # hit bottom edge
        return value - hi
    return 0.0


def create_clamping_ballistic(pixels, lo, hi, velocity, dpr=3.0):
    """ClampingScrollPhysics.createBallisticSimulation, scroll_physics.dart:892-925."""
    tol = tolerance_for(dpr)
    if out_of_range(pixels, lo, hi):
        end = hi if pixels > hi else lo
        return ScrollSpringSimulation(DEFAULT_SPRING, pixels, end, min(0.0, velocity), tolerance=tol)
    if abs(velocity) < tol.velocity:
        return None
    if velocity > 0.0 and pixels >= hi:
        return None
    if velocity < 0.0 and pixels <= lo:
        return None
    return ClampingScrollSimulation(pixels, velocity, tolerance=tol)


def clamping_fling_velocity(finger_velocity_px_s, finger_offset_px):
    """Recognizer level (monodrag.dart:942-962) with the limits of ClampingScrollPhysics:
    minFlingVelocity 50, minFlingDistance 18, maxFlingVelocity 8000 (scroll_physics.dart:457-472).

    Takes the estimate of the plain VelocityTracker (lsq_velocity_estimate; after 40 ms without
    a sample both are 0, velocity_tracker.dart:181-188). Returns the finger velocity dy of the
    DragEndDetails (0 if not a fling); the scroll velocity for goBallistic is its negative."""
    if not (abs(finger_velocity_px_s) > K_MIN_FLING_VELOCITY and abs(finger_offset_px) > K_TOUCH_SLOP):
        return 0.0
    return _clamp(finger_velocity_px_s, -K_MAX_FLING_VELOCITY, K_MAX_FLING_VELOCITY)


class SpringSimulation(ScrollSpringSimulation):
    """The plain SpringSimulation (spring_simulation.dart:204-262, snapToEnd false): x does not snap."""

    def x(self, t):
        return self._end + self._sol.x(t)


class StretchController:
    """_StretchController (widgets/overscroll_indicator.dart:837-1029) together with the
    notification handling of _StretchingOverscrollIndicatorState (:718-780).

    overscroll: the stretch, -1..1; negative = pulled at the leading (top) edge. It is drawn
    with stretchStrength = -overscroll (:808), see stretch_scale()."""

    def __init__(self):
        self.overscroll = 0.0       # _overscrollNotifier.value
        self.total = 0.0            # _totalOverscroll, lp
        self._interrupted = 0.0     # _interruptedOverscroll
        self._sim = None            # the simulation of _controller
        self._value = 0.0           # _controller.value
        self._start = None          # frame time of t = 0 (ms); None = the next frame

    @property
    def animating(self):
        return self._sim is not None

    def _set(self, value):          # :846-848
        self.overscroll = _clamp(value, -1.0, 1.0)

    def _animate(self, velocity, frame_ms):   # :945-952, 991-1006
        self._sim = SpringSimulation(STRETCH_SPRING, self.overscroll, 0.0, velocity * STRETCH_TIME_CORRECTION)
        self._value = self._sim.x(0.0)
        # a Ticker started inside a frame takes that frame's time stamp (scheduler/ticker.dart:202-205)
        self._start = frame_ms

    def absorb_impact(self, velocity, frame_ms=None):   # :957-968
        if velocity == 0.0:
            return
        self._animate(_clamp(velocity * STRETCH_ABSORB_IMPACT_VELOCITY_FRICTION,
                             -STRETCH_MAX_ABSORB_IMPACT_VELOCITY, STRETCH_MAX_ABSORB_IMPACT_VELOCITY), frame_ms)

    def scroll_end(self, velocity, frame_ms=None):      # :971-984
        if velocity == 0.0 and self.overscroll == 0.0:
            return
        scaled = _clamp(-(velocity * STRETCH_FLING_VELOCITY_FRICTION),
                        -STRETCH_MAX_FLING_VELOCITY, STRETCH_MAX_FLING_VELOCITY)
        if self._sim is None:
            self._animate(scaled, frame_ms)

    def pull(self, normalized_overscroll):              # :1012-1029
        if self._sim is not None:
            self._interrupted = self._value
            self._sim = None
        distance = abs(normalized_overscroll)
        linear = STRETCH_INTENSITY * distance
        exponential = STRETCH_INTENSITY * (1 - math.exp(-distance * STRETCH_EXPONENTIAL_SCALAR))
        sign = (normalized_overscroll > 0) - (normalized_overscroll < 0)
        # _interruptedOverscroll is only cleared when an animation runs to its end (:999)
        self._set(sign * (linear + exponential) + self._interrupted)

    def tick(self, frame_ms):
        """One frame of the running animation (AnimationController._tick, then the listener
        :993-996; when the simulation is done, whenComplete :997-1002 runs before the build)."""
        if self._sim is None:
            return
        if self._start is None:
            self._start = frame_ms
        t = _elapsed_s(frame_ms, self._start)
        self._value = self._sim.x(t)
        self._set(self._value)
        if self._sim.is_done(t):
            self._set(0.0)
            self._interrupted = 0.0
            self._sim = None

    # _StretchingOverscrollIndicatorState._handleScrollNotification
    def on_overscroll(self, overscroll, velocity, drag, viewport, frame_ms=None):   # :727-757
        self.total += overscroll
        if velocity != 0.0:
            self.absorb_impact(velocity, frame_ms)
        elif drag:
            self.pull(_clamp(self.total / viewport, -1.0, 1.0))

    def on_scroll_end(self, finger_velocity, frame_ms=None):                        # :758-773
        self.total = 0.0
        self.scroll_end(finger_velocity, frame_ms)

    def on_scroll_update(self, frame_ms=None):                                      # :774-777
        self.total = 0.0
        self.scroll_end(0.0, frame_ms)


def stretch_scale(overscroll):
    """StretchEffect without shader filters (widgets/stretch_effect.dart:73-110): the scale along
    the scroll axis and the viewport edge that stays in place."""
    strength = -overscroll   # overscroll_indicator.dart:808
    return 1.0 + abs(strength), "top" if strength > 0 else "bottom"


class ClampingScrollable:
    """A vertical Scrollable with Flutter's Android defaults: ScrollPositionWithSingleContext
    with ClampingScrollPhysics under a StretchingOverscrollIndicator.

    Events (hold, drag_*) happen between frames; frame(t_ms) is one frame. An animation that an
    event starts has t = 0 at the next frame, one started inside a frame at that frame."""

    def __init__(self, pixels, lo, hi, viewport, dpr=3.0):
        self.pixels, self.lo, self.hi, self.viewport, self.dpr = pixels, lo, hi, viewport, dpr
        self.stretch = StretchController()
        self.activity = "idle"     # idle, hold, drag, ballistic
        self.sim = None
        self._sim_start = None
        self.sim_t = 0.0

    @property
    def settled(self):
        return self.activity != "ballistic" and not self.stretch.animating

    @property
    def phase(self):
        return "stretch" if self.activity == "idle" and self.stretch.animating else self.activity

    @property
    def velocity(self):
        return self.sim.dx(self.sim_t) if self.activity == "ballistic" else 0.0

    def _begin(self, activity, end_velocity=0.0, frame_ms=None):
        """ScrollPosition.beginActivity (scroll_position.dart:1011-1036): leaving a scrolling
        activity for one that is not sends a ScrollEndNotification; only a drag's carries the
        finger velocity (scroll_activity.dart:526-535)."""
        was_scrolling = self.activity in ("drag", "ballistic")
        self.activity = activity
        if activity != "ballistic":
            self.sim = None
        if was_scrolling and activity not in ("drag", "ballistic"):
            self.stretch.on_scroll_end(end_velocity, frame_ms)

    def set_pixels(self, value, velocity=0.0, drag=False, frame_ms=None):
        """ScrollPosition.setPixels (scroll_position.dart:366-400). Returns the overscroll."""
        if value == self.pixels:
            return 0.0
        overscroll = clamping_apply_boundary_conditions(self.pixels, self.lo, self.hi, value)
        old = self.pixels
        self.pixels = value - overscroll
        if self.pixels != old:
            self.stretch.on_scroll_update(frame_ms)
        if abs(overscroll) > PRECISION_ERROR_TOLERANCE:
            self.stretch.on_overscroll(overscroll, velocity, drag, self.viewport, frame_ms)
            return overscroll
        return 0.0

    def hold(self):
        """Touch down (ScrollPositionWithSingleContext.hold): stops a running fling."""
        self._begin("hold")

    def drag_start(self):
        self._begin("drag")

    def drag_update(self, delta):
        """Finger delta (positive = down). No start threshold, no friction:
        dragStartDistanceMotionThreshold is null and applyPhysicsToUserOffset the identity."""
        if delta != 0.0:
            self.set_pixels(self.pixels - delta, drag=True)

    def drag_end(self, finger_velocity):
        """finger_velocity: clamping_fling_velocity(...). ScrollDragController.end, no carried momentum."""
        self.go_ballistic(-finger_velocity, end_velocity=finger_velocity)

    def go_ballistic(self, velocity, frame_ms=None, end_velocity=0.0):
        sim = create_clamping_ballistic(self.pixels, self.lo, self.hi, velocity, self.dpr)
        if sim is None:
            self._begin("idle", end_velocity, frame_ms)
            return
        self._begin("ballistic")
        self.sim, self._sim_start, self.sim_t = sim, frame_ms, 0.0

    def frame(self, frame_ms):
        # the indicator's ticker is the older one whenever both run, so it ticks first
        self.stretch.tick(frame_ms)
        if self.activity != "ballistic":
            return
        if self._sim_start is None:
            self._sim_start = frame_ms
        t = self.sim_t = _elapsed_s(frame_ms, self._sim_start)
        done = self.sim.is_done(t)
        # AnimationController.velocity is 0 once the simulation is done (animation_controller.dart:401-408)
        overscroll = self.set_pixels(self.sim.x(t), velocity=0.0 if done else self.sim.dx(t), frame_ms=frame_ms)
        if overscroll != 0.0:        # BallisticScrollActivity._tick: applyMoveTo failed -> goIdle
            self._begin("idle", frame_ms=frame_ms)
        elif done:
            self.go_ballistic(0.0, frame_ms)


def run_clamping(sc, start_ms, dt_ms, t_limit_ms=30000.0):
    """Frames every dt_ms from start_ms until the scrollable and its stretch are at rest.
    Returns rows (t_ms, pixels, velocity, phase, stretch)."""
    rows = []
    n = 0
    while True:
        t = start_ms + n * dt_ms
        sc.frame(t)
        rows.append((t, sc.pixels, sc.velocity, sc.phase, sc.stretch.overscroll))
        if sc.settled or n * dt_ms > t_limit_ms:
            return rows
        n += 1


# ---------------------------------------------------------------- Output
def out(rows, header):
    w = sys.stdout.write
    w(",".join(header) + "\n")
    for row in rows:
        w(",".join(_fmt(v) for v in row) + "\n")


def _fmt(v):
    if isinstance(v, str):
        return v
    return format(v + 0.0, ".10g")


def info(msg):
    sys.stderr.write(msg + "\n")


# ---------------------------------------------------------------- Commands
def cmd_overdrag(a):
    pts = [float(p) for p in a.drag.split(":")]
    if len(pts) < 2:
        sys.exit("--drag needs at least start:end")
    step = a.finger_speed / a.event_hz
    dt = 1.0 / a.event_hz
    # generate finger positions as events
    fingers = [pts[0]]
    for p0, p1 in zip(pts, pts[1:]):
        n = max(1, int(math.ceil(abs(p1 - p0) / step)))
        for k in range(1, n + 1):
            fingers.append(p0 + (p1 - p0) * k / n)
    pixels = a.pixels if a.pixels is not None else a.min
    rows = [(0.0, fingers[0], pixels, -pixels if pixels < a.min else max(0.0, pixels - a.max))]
    ctrl = DragController(0.0, None if a.no_threshold else DRAG_START_MOTION_THRESHOLD)
    slop_left = K_TOUCH_SLOP if a.slop else None
    acc = 0.0
    samples = [(0.0, fingers[0])]
    for i in range(1, len(fingers)):
        ts = i * dt
        delta = fingers[i] - fingers[i - 1]
        samples.append((ts, fingers[i]))
        if slop_left is not None:
            acc += delta
            if abs(acc) > slop_left:      # monodrag.dart:704-710 + 805-808 (DragStartBehavior.start)
                slop_left = None          # the event that crosses the threshold is swallowed entirely
                ctrl = DragController(ts, ctrl.threshold)
            delta = 0.0
        else:
            delta = ctrl.update(delta, ts)
        if delta != 0.0:
            pixels = pixels - apply_physics_to_user_offset(pixels, a.min, a.max, a.viewport, delta, a.rate)
        over = (a.min - pixels) if pixels < a.min else max(0.0, pixels - a.max)
        rows.append((ts * 1000.0, fingers[i], pixels, over))
    out(rows, ["t_ms", "finger_px", "pixels", "overscroll_px"])
    v, off = ios_velocity_estimate(samples)
    info(f"# End: pixels={pixels:.4f}, finger distance={fingers[-1]-fingers[0]:.1f} lp, "
         f"iOS tracker v={v:.1f} lp/s (finger), fling v (scroll)={gesture_fling_velocity(v, off, a.rate):.1f} lp/s")


def _ballistic_cmd(a, velocity):
    v = velocity
    if not a.raw:
        mx = MAX_FLING[a.rate]
        if abs(v) <= BOUNCING_MIN_FLING_VELOCITY:
            v = 0.0
        v = max(-mx, min(mx, v))
        if a.carried:
            held = a.carried
            cv = carried_momentum(held)
            ctrl = DragController(0.0, carried_velocity=cv)
            v = ctrl.end_velocity(v)
    rows, sim = run_ballistic(a.pixels, a.min, a.max, v, a.dt_ms / 1000.0, a.dpr, a.rate)
    out([(r[0] * 1000.0, r[1], r[2], r[3]) for r in rows], ["t_ms", "pixels", "velocity", "phase"])
    tol = tolerance_for(a.dpr)
    msg = f"# v_start={v:.3f} lp/s, tol.v={tol.velocity:.4f} lp/s, tol.d={tol.distance:.4f} lp"
    if sim is None:
        msg += ", no simulation (idle)"
    else:
        if sim._friction is not None:
            msg += f", friction.finalX={sim._friction.final_x:.3f}"
        if math.isfinite(sim._spring_time):
            msg += f", springTime={sim._spring_time*1000:.3f} ms, v_transfer={sim.spring_start_velocity:.3f}"
        msg += f", end t={rows[-1][0]*1000:.3f} ms at pixels={rows[-1][1]:.4f}"
    info(msg)


def cmd_fling(a):
    _ballistic_cmd(a, a.velocity)


def cmd_release(a):
    _ballistic_cmd(a, a.velocity)


def _route_rows(forward, dt):
    """Push: controller.forward() 0->1, pop: reverse() 1->0, each 500 ms linear (routes.dart:148, 232-242)."""
    rows = []
    n_end = int(math.ceil(TRANSITION_DURATION_S / dt - 1e-9))
    for n in range(n_end + 1):
        t = min(n * dt, TRANSITION_DURATION_S)
        f = t / TRANSITION_DURATION_S
        v = f if forward else 1.0 - f
        if forward:   # CurvedAnimation direction stays latched until the end (animations.dart:419-425)
            prim = FAST_EASE_IN_TO_SLOW_EASE_OUT.transform(v)
            sec = LINEAR_TO_EASE_OUT.transform(v)
        else:
            prim = Flipped(FAST_EASE_IN_TO_SLOW_EASE_OUT).transform(v)
            sec = EASE_IN_TO_LINEAR.transform(v)
        shadow = LINEAR_TO_EASE_OUT.transform(v)   # no reverseCurve (route.dart:543-546)
        barrier = EASE.transform(v)                # routes.dart:1872, 2306-2312
        rows.append((t * 1000.0, v, 1.0 - prim, PARALLAX * sec, shadow * SHADOW_ALPHA, barrier * BARRIER_ALPHA))
    return rows


ROUTE_HEADER = ["t_ms", "controller", "top_dx_frac", "bottom_dx_frac", "shadow_alpha", "barrier_alpha"]


def cmd_route(a):
    rows = _route_rows(not a.reverse, a.dt_ms / 1000.0)
    out(rows, ROUTE_HEADER)
    info("# top_dx_frac: top (new) page, fraction of the width (1 = fully off to the right). "
         "bottom_dx_frac: bottom page (0..-1/3). shadow_alpha: alpha of the edge shadow (black, gradient 5% of the width). "
         "barrier_alpha: dimming over the bottom page (black).")


def backswipe_decision(width, release_x, finger_velocity, raw=False, drag_distance=None):
    """_CupertinoBackGestureController.dragEnd, route.dart:851-912.

    release_x: offset of the top page in lp at release -> controller.value = 1 - x/width.
    finger_velocity: horizontal finger velocity in lp/s (positive = to the right).
    """
    value = min(1.0, max(0.0, 1.0 - release_x / width))
    v = finger_velocity
    if not raw:  # HorizontalDragGestureRecognizer: isFlingGesture + clamping (monodrag.dart:1007-1019)
        dist = release_x if drag_distance is None else drag_distance
        if not (abs(v) > K_MIN_FLING_VELOCITY and abs(dist) > K_TOUCH_SLOP):
            v = 0.0
        v = max(-K_MAX_FLING_VELOCITY, min(K_MAX_FLING_VELOCITY, v))
    vel = v / width  # route.dart:764 widths per second
    if abs(vel) >= BACK_MIN_FLING_VELOCITY:
        forward = vel <= 0
        reason = f"|v|={abs(vel):.3f} widths/s >= 1.0 -> by direction"
    else:
        forward = value > 0.5
        reason = f"|v|={abs(vel):.3f} widths/s < 1.0 -> by position (value {value:.3f} > 0.5?)"
    return value, vel, forward, reason


def cmd_backswipe(a):
    value, vel, forward, reason = backswipe_decision(a.width, a.release_x, a.velocity, a.raw, a.fling_offset)
    target = 1.0 if forward else 0.0
    dt = a.dt_ms / 1000.0
    rows = []
    if value == target:
        rows.append((0.0, value, (1 - value) * a.width, PARALLAX * value * a.width,
                     SHADOW_ALPHA * value, BARRIER_ALPHA * EASE.transform(value)))
    else:
        n_end = int(math.ceil(DROPPED_SWIPE_DURATION_S / dt - 1e-9))
        for n in range(n_end + 1):
            t = min(n * dt, DROPPED_SWIPE_DURATION_S)
            f = t / DROPPED_SWIPE_DURATION_S
            c = value if f == 0.0 else target if f == 1.0 else value + (target - value) * FAST_EASE_IN_TO_SLOW_EASE_OUT.transform(f)
            # linearTransition stays active during the settle animation (route.dart:899-911):
            rows.append((t * 1000.0, c, (1 - c) * a.width, PARALLAX * c * a.width,
                         SHADOW_ALPHA * c, BARRIER_ALPHA * EASE.transform(c)))
    out(rows, ["t_ms", "controller", "top_dx_px", "bottom_dx_px", "shadow_alpha", "barrier_alpha"])
    info(f"# Decision: {'cancel (page stays)' if forward else 'complete (pop)'}; {reason}; "
         f"fixed duration {DROPPED_SWIPE_DURATION_S*1000:.0f} ms, curve fastEaseInToSlowEaseOut")


def cmd_velocity(a):
    samples = []
    for tok in a.samples.split(","):
        t, p = tok.split(":")
        samples.append((float(t) / 1000.0, float(p)))
    vi, oi = ios_velocity_estimate(samples)
    vl, ol = lsq_velocity_estimate(samples)
    vm, om = macos_velocity_estimate(samples)
    out([(samples[-1][0] * 1000.0, vi, oi, gesture_fling_velocity(vi, oi), vl, ol,
          vm, om, gesture_fling_velocity(vm, om, "fast"))],
        ["t_ms", "ios_v", "ios_offset", "scroll_fling_v_ios", "lsq_v", "lsq_offset",
         "macos_v", "macos_offset", "scroll_fling_v_macos"])


CLAMPING_HEADER = ["t_ms", "pixels", "velocity", "phase", "stretch"]


def cmd_clamping_fling(a):
    v = a.velocity
    if not a.raw:
        v = -clamping_fling_velocity(-v, math.inf)
    sc = ClampingScrollable(a.pixels, a.min, a.max, a.viewport, a.dpr)
    sc.go_ballistic(v)
    sim = sc.sim
    rows = run_clamping(sc, 0.0, a.dt_ms)
    out(rows, CLAMPING_HEADER)
    msg = f"# v_start={v:.3f} lp/s"
    if isinstance(sim, ClampingScrollSimulation):
        msg += f", duration={sim.duration*1000:.3f} ms, distance={sim.distance:.3f} lp"
    elif sim is None:
        msg += ", no simulation (idle)"
    else:
        msg += ", out of range: spring to the edge"
    peak = max(rows, key=lambda r: abs(r[4]))
    if peak[4] != 0.0:
        scale, edge = stretch_scale(peak[4])
        msg += f", stretch peak {peak[4]:.6f} at {peak[0]:.0f} ms (scale {scale:.6f} from the {edge})"
    info(msg + f", end t={rows[-1][0]:.3f} ms at pixels={rows[-1][1]:.4f}")


def cmd_clamping_drag(a):
    pts = [float(p) for p in a.drag.split(":")]
    if len(pts) < 2:
        sys.exit("--drag needs at least start:end")
    step = a.finger_speed / a.event_hz
    dt = 1000.0 / a.event_hz
    fingers = [pts[0]]
    for p0, p1 in zip(pts, pts[1:]):
        n = max(1, int(math.ceil(abs(p1 - p0) / step)))
        for k in range(1, n + 1):
            fingers.append(p0 + (p1 - p0) * k / n)
    sc = ClampingScrollable(a.pixels if a.pixels is not None else a.min, a.min, a.max, a.viewport, a.dpr)
    samples = [(0.0, fingers[0])]
    sc.hold()
    acc = 0.0
    if not a.slop:
        sc.drag_start()
    rows = [(0.0, fingers[0], sc.pixels, sc.phase, sc.stretch.overscroll)]
    for i in range(1, len(fingers)):
        ts = i * dt
        delta = fingers[i] - fingers[i - 1]
        samples.append((math.floor(ts * 1000.0 + 0.5) / 1e6, fingers[i]))   # a Duration: whole microseconds
        if sc.activity != "drag":
            acc += delta
            if abs(acc) > K_TOUCH_SLOP:   # DragStartBehavior.start: the travel so far is dropped
                sc.drag_start()
        else:
            sc.drag_update(delta)
        sc.frame(ts)
        rows.append((ts, fingers[i], sc.pixels, sc.phase, sc.stretch.overscroll))
    lift = (len(fingers) - 1) * dt + a.lift_delay_ms
    v, off = (0.0, 0.0) if math.floor(a.lift_delay_ms) > 40 else lsq_velocity_estimate(samples)
    fv = clamping_fling_velocity(v, off)
    if sc.activity == "drag":
        sc.drag_end(fv)
    else:
        sc.go_ballistic(0.0)   # the recognizer gave up: the hold is canceled
    for r in run_clamping(sc, lift, a.dt_ms if a.dt_ms else dt):
        rows.append((r[0], fingers[-1], r[1], r[3], r[4]))
    out(rows, ["t_ms", "finger_px", "pixels", "phase", "stretch"])
    info(f"# lift at {lift:.3f} ms: tracker v={v:.1f} lp/s (finger), offset {off:.1f}, fling v (scroll)={-fv:.1f} lp/s; "
         f"end t={rows[-1][0]:.3f} ms at pixels={rows[-1][2]:.4f}")


def cmd_stretch(a):
    st = StretchController()
    if a.impact is not None:
        st.absorb_impact(a.impact)
        what = f"impact {a.impact:.1f} lp/s"
    else:
        st.on_overscroll(a.pull, 0.0, True, a.viewport)
        what = f"pull {a.pull:.1f} lp of {a.viewport:.0f} -> stretch {st.overscroll:.6f}"
        st.on_scroll_end(a.release_velocity)
    rows = []
    n = 0
    while True:
        t = n * a.dt_ms
        st.tick(t)
        rows.append((t, st.overscroll, stretch_scale(st.overscroll)[0]))
        if not st.animating:
            break
        n += 1
    out(rows, ["t_ms", "stretch", "scale"])
    peak = max(rows, key=lambda r: abs(r[1]))
    info(f"# {what}; peak {peak[1]:.6f} at {peak[0]:.0f} ms (scale {peak[2]:.6f} from the "
         f"{stretch_scale(peak[1])[1]}), at rest after {rows[-1][0]:.0f} ms")


def _selftest_fast(check):
    """The fast deceleration rate and the tracker of macOS (trackpad scrolling)."""
    s = FAST_SPRING
    check("Fast spring 0.3/75/1.3 is overdamped", s.damping ** 2 - 4 * s.mass * s.stiffness > 0, f"c={s.damping:.4f}")
    fr = FrictionSimulation(FRICTION_DRAG, 0.0, 3000.0, constant_deceleration=CONSTANT_DECELERATION["fast"])
    check("Fast fling 3000: stops where dx = 0, before the normal one",
          abs(fr.dx(fr._final_time - 1e-9)) < 1e-3 and fr.x(fr._final_time + 1.0) == fr.final_x
          and fr.final_x < 3000 / -math.log(FRICTION_DRAG), f"{fr.final_x:.2f} lp at {fr._final_time*1000:.1f} ms")
    neg = FrictionSimulation(FRICTION_DRAG, 0.0, -3000.0, constant_deceleration=CONSTANT_DECELERATION["fast"])
    check("Fast fling: the deceleration follows the velocity's sign", abs(neg.final_x + fr.final_x) < 1e-9)
    rows, sim = run_ballistic(4900, 0, 5000, 3000, 0.001, rate="fast")
    check("Fast fling past the edge ends exactly at max with the fast spring",
          rows[-1][1] == 5000.0 and sim.spring is FAST_SPRING)
    g = 0.26 * (1 - 100 / 932) ** 2
    check("Fast friction 0.26*(1-100/932)^2 at 100 lp overscroll",
          abs(apply_physics_to_user_offset(-100, 0, 5000, 932, 1.0, "fast") - g) < 1e-12)
    check("Fast rate eases back 1:1", apply_physics_to_user_offset(-100, 0, 5000, 932, -5.0, "fast") == -5.0)
    check("Fast fling v is clamped at 64000", gesture_fling_velocity(-90000, -100, "fast") == 64000.0)
    smp = [(i * 0.008, i * 10.0) for i in range(10)]
    check("macOS tracker, constant motion 1250 lp/s", abs(macos_velocity_estimate(smp)[0] - 1250) < 1e-6)
    # pair velocities 1000, 2000, 4000 lp/s (old to new): 0.15/0.65/0.2 against 0.6/0.35/0.05
    smp = [(0.0, 0.0), (0.010, 10.0), (0.020, 30.0), (0.030, 70.0)]
    check("macOS tracker weights 0.15/0.65/0.2", abs(macos_velocity_estimate(smp)[0] - 2250.0) < 1e-9
          and abs(ios_velocity_estimate(smp)[0] - 1500.0) < 1e-9)


def _selftest_clamping(check):
    sim = ClampingScrollSimulation(0.0, 3000.0)
    check("Clamping fling 3000: ends at position + distance", sim.x(sim.duration) == sim.distance and sim.dx(sim.duration) == 0.0,
          f"{sim.distance:.2f} lp in {sim.duration*1000:.0f} ms")
    ref_v = CLAMPING_FRICTION * CLAMPING_PHYSICAL_COEFF / CLAMPING_INFLEXION
    android = CLAMPING_FRICTION * CLAMPING_PHYSICAL_COEFF * math.exp(
        math.log(3000.0 / ref_v) * CLAMPING_DECELERATION_RATE / (CLAMPING_DECELERATION_RATE - 1.0))
    check("Clamping fling distance = Android's getSplineFlingDistance", abs(sim.distance - android) < 1e-9)
    check("Boundary: in range moves freely", clamping_apply_boundary_conditions(100, 0, 5000, 60) == 0.0)
    check("Boundary: crossing the top edge keeps the rest", clamping_apply_boundary_conditions(10, 0, 5000, -25) == -25.0)
    check("Boundary: at the edge nothing moves outward", clamping_apply_boundary_conditions(5000, 0, 5000, 5007) == 7.0)
    check("No ballistic toward the edge it rests at", create_clamping_ballistic(0, 0, 5000, -3000) is None)
    check("Out of range: spring without outward velocity",
          isinstance(create_clamping_ballistic(-50, 0, 5000, 900), ScrollSpringSimulation))
    check("Fling rule: 60 lp/s over 20 lp is a fling, 50 is not",
          clamping_fling_velocity(60, 20) == 60 and clamping_fling_velocity(50, 20) == 0.0)
    sc = ClampingScrollable(4900, 0, 5000, 932)
    sc.go_ballistic(3000)
    rows = run_clamping(sc, 0.0, 1.0)
    hit = next(r for r in rows if r[1] == 5000.0)
    check("Fling into the bottom edge stops there", rows[-1][1] == 5000.0 and all(r[1] <= 5000.0 for r in rows),
          f"hit at {hit[0]:.0f} ms")
    check("Impact stretches from the bottom and recedes to 0",
          max(r[4] for r in rows) > 0.01 and rows[-1][4] == 0.0 and stretch_scale(0.02)[1] == "bottom",
          f"peak {max(r[4] for r in rows):.5f}")
    st = StretchController()
    st.on_overscroll(-932.0, 0.0, True, 932.0)
    check("Pull by a viewport stretches by 0.016 * (2 - e^(-e/0.33))",
          abs(st.overscroll + 0.016 * (2 - math.exp(-math.e / 0.33))) < 1e-15 and stretch_scale(st.overscroll)[1] == "top",
          f"{st.overscroll:.6f}")
    sc = ClampingScrollable(0, 0, 5000, 932)
    sc.hold()
    sc.drag_start()
    sc.drag_update(100.0)
    pulled = sc.stretch.overscroll
    sc.drag_update(-40.0)
    check("Dragging back moves 1:1 at once and starts the recede",
          sc.pixels == 40.0 and sc.stretch.animating and sc.stretch.overscroll == pulled and pulled < 0)
    s = STRETCH_SPRING
    check("Stretch spring is underdamped", s.damping ** 2 - 4 * s.mass * s.stiffness < 0, f"k={s.stiffness:.3f} c={s.damping:.4f}")


# ---------------------------------------------------------------- Android page transition
# MaterialPageRoute on TargetPlatform.android (docs/flutter-reference.md, section 17):
# material/page_transitions_theme.dart (FadeForwardsPageTransitionsBuilder),
# material/predictive_back_page_transitions_builder.dart (_PredictiveBackSharedElementPageTransition),
# widgets/dual_transition_builder.dart, widgets/routes.dart:566-620 (the predictive back hooks).
# Cross-check against the real SDK: see docs/flutter-reference.md, section 17.6.
FADE_FORWARDS_MS = 450                     # page_transitions_theme.dart:470 (push and pop)
FADE_FORWARDS_DURATION_S = FADE_FORWARDS_MS / 1000.0
FADE_FORWARDS_SHIFT = 0.25                 # :382, :389, :491, :496  fraction of the width
PREDICTIVE_MIN_SCALE = 0.90                # predictive_back_page_transitions_builder.dart:342
PREDICTIVE_DIVISION_FACTOR = 20.0          # :343
PREDICTIVE_MARGIN = 8.0                    # :344
PREDICTIVE_Y_POSITION_FACTOR = 0.1         # :345
PREDICTIVE_COMMIT_MS = 400                 # :353
PREDICTIVE_BORDER_RADIUS = 32.0            # :365


class Interval:
    """animation/curves.dart:158-187."""

    def __init__(self, begin, end, curve=None):
        self.begin, self.end, self.curve = begin, end, curve

    def transform(self, t):
        if t == 0.0 or t == 1.0:
            return t
        t = min(1.0, max(0.0, (t - self.begin) / (self.end - self.begin)))
        if t == 0.0 or t == 1.0 or self.curve is None:
            return t
        return self.curve.transform(t)


EASE_OUT = Cubic(0.0, 0.0, 0.58, 1.0)                    # curves.dart:1623
EASE_IN_OUT_CUBIC_EMPHASIZED = ThreePointCubic(          # curves.dart:1772-1778
    (0.05, 0.0), (0.133333, 0.06), (0.166666, 0.4), (0.208333, 0.82), (0.25, 1.0))
FADE_FORWARDS_FADE_IN = Interval(0.0, 0.75)              # page_transitions_theme.dart:504
FADE_FORWARDS_FADE_OUT = Interval(0.0, 0.25)             # :510
PREDICTIVE_COMMIT_INTERVAL = Interval(                   # predictive_back_...dart:355-359
    0.0, PREDICTIVE_COMMIT_MS / FADE_FORWARDS_MS, EASE_IN_OUT_CUBIC_EMPHASIZED)  # 400 / 450 as in Dart


def _tween(begin, end, t):
    """Tween.transform, animation/tween.dart:362-370."""
    if t == 0.0:
        return begin
    if t == 1.0:
        return end
    return begin + (end - begin) * t


def fade_forwards_primary(v, reverse):
    """_FadeForwardsPageTransition (page_transitions_theme.dart:392-424): the route's own
    animation at value v. reverse: DualTransitionBuilder's effective status is reverse or
    completed (the page leaves), else dismissed or forward (the page enters).
    -> (dx as a fraction of the width, opacity)"""
    if not reverse:
        e = EASE_IN_OUT_CUBIC_EMPHASIZED.transform(v)
        return _tween(FADE_FORWARDS_SHIFT, 0.0, e), _tween(0.0, 1.0, FADE_FORWARDS_FADE_IN.transform(v))
    r = 1.0 - v  # ReverseAnimation
    e = EASE_IN_OUT_CUBIC_EMPHASIZED.transform(r)
    return _tween(0.0, FADE_FORWARDS_SHIFT, e), _tween(1.0, 0.0, FADE_FORWARDS_FADE_OUT.transform(r))


def fade_forwards_secondary(s, reverse):
    """FadeForwardsPageTransitionsBuilder._delegatedTransition (:512-553): the animation of
    the route above at value s. reverse: that animation's effective status is reverse or
    completed (this page comes back or is covered), else dismissed or forward (this page
    is being covered). -> (dx as a fraction of the width, opacity)"""
    if not reverse:
        e = EASE_IN_OUT_CUBIC_EMPHASIZED.transform(s)
        return _tween(0.0, -FADE_FORWARDS_SHIFT, e), _tween(1.0, 0.0, FADE_FORWARDS_FADE_OUT.transform(s))
    q = 1.0 - s  # ReverseAnimation
    e = EASE_IN_OUT_CUBIC_EMPHASIZED.transform(q)
    return _tween(-FADE_FORWARDS_SHIFT, 0.0, e), _tween(0.0, 1.0, FADE_FORWARDS_FADE_IN.transform(q))


def predictive_back_y_shift(touch_dy, height):
    """_getYShiftPosition (predictive_back_...dart:406-420). touch_dy: current minus start
    touch y as the platform reports them (Android: physical pixels); height: of the screen."""
    y_max = height / PREDICTIVE_DIVISION_FACTOR - PREDICTIVE_MARGIN
    sign = (touch_dy > 0) - (touch_dy < 0)
    eased = EASE_OUT.transform(min(1.0, max(0.0, abs(touch_dy) / height))) * sign * y_max
    return min(y_max, max(-y_max, eased))


def predictive_back_gesture(v, y_shift, width, right_edge=False):
    """_PredictiveBackSharedElementPageTransition before the commit (:422-457, :505-533):
    controller value v = 1 - progress. -> (offset x, offset y, scale, opacity, radius);
    the offset lies inside the scale (see placed())."""
    x_shift = width / PREDICTIVE_DIVISION_FACTOR - PREDICTIVE_MARGIN
    b = 1.0 - v  # _bounceAnimation = ReverseAnimation(animation)
    return (_tween(-x_shift if right_edge else x_shift, 0.0, v), y_shift,
            _tween(1.0, PREDICTIVE_MIN_SCALE, b), 1.0, _tween(0.0, PREDICTIVE_BORDER_RADIUS, b))


def predictive_back_commit(v, last_bounce, last_drag, height):
    """The same after the commit: the controller was set to 1 and runs back to 0
    (routes.dart:600-606); last_bounce and last_drag are what the last frame of the gesture
    showed (1 - its controller value, its offset)."""
    a = PREDICTIVE_COMMIT_INTERVAL.transform(1.0 - v)  # _curvedAnimationReversed
    b = _tween(0.0, last_bounce, PREDICTIVE_COMMIT_INTERVAL.transform(v))
    return (_tween(last_drag[0], height * PREDICTIVE_Y_POSITION_FACTOR, a), _tween(last_drag[1], 0.0, a),
            _tween(1.0, PREDICTIVE_MIN_SCALE, b), _tween(1.0, 0.0, a), _tween(0.0, PREDICTIVE_BORDER_RADIUS, b))


def placed(state, width, height):
    """Transform.scale about the centre around Transform.translate: where the page's top
    left corner is on the screen. state as returned above -> (x, y, scale, opacity, radius)"""
    ox, oy, scale, opacity, radius = state
    return (width / 2 + scale * (ox - width / 2), height / 2 + scale * (oy - height / 2), scale, opacity, radius)


def _controller_rows(begin, end, duration_s, dt):
    """AnimationController.forward()/reverse(): linear, the duration times the remaining
    fraction, rounded to microseconds (animation_controller.dart:640-684, 973-1000)."""
    dur = math.floor(duration_s * abs(end - begin) * 1e6 + 0.5) / 1e6
    if dur == 0.0:
        return [(0.0, end)]
    rows = []
    for n in range(int(math.ceil(dur / dt - 1e-9)) + 1):
        f = min(1.0, max(0.0, n * dt / dur))
        rows.append((min(n * dt, dur), begin if f == 0.0 else end if f == 1.0 else begin + (end - begin) * f))
    return rows


ANDROID_ROUTE_HEADER = ["t_ms", "controller", "top_x", "top_y", "top_scale", "top_opacity", "top_radius",
                        "bottom_x", "bottom_y", "bottom_scale", "bottom_opacity", "bottom_radius"]
_IDENTITY = (0.0, 0.0, 1.0, 1.0, 0.0)


def android_route_rows(forward, width, dt, start=None):
    """Push (controller 0 -> 1) or pop (1 -> 0) of a MaterialPageRoute on Android, 450 ms.
    start: the controller value a pop starts from (a pop during the push: the push's
    transition runs backwards, dual_transition_builder.dart:121-151)."""
    begin = (0.0 if forward else 1.0) if start is None else start
    reverse = not forward and start is None
    rows = []
    for t, v in _controller_rows(begin, 1.0 if forward else 0.0, FADE_FORWARDS_DURATION_S, dt):
        tx, to = fade_forwards_primary(v, reverse)
        bx, bo = fade_forwards_secondary(v, reverse)
        rows.append((t * 1000.0, v, tx * width, 0.0, 1.0, to, 0.0, bx * width, 0.0, 1.0, bo, 0.0))
    return rows


def predictive_back_rows(width, height, progress, touch_dy, right_edge, end, dt, page=None):
    """The top page for a back gesture at `progress` with the finger touch_dy below its
    start; end: None (that one state), "commit" or "cancel" (the animation that follows).
    The page below is drawn unchanged throughout. width, height: of the screen
    (MediaQuery); page: (width, height) of the page if it does not fill the screen."""
    page = page or (width, height)
    v0 = 1.0 - min(1.0, max(0.0, progress))
    held = predictive_back_gesture(v0, predictive_back_y_shift(touch_dy, height), width, right_edge)
    if end is None:
        states = [(0.0, v0, held)]
    elif end == "commit" and v0 == 0.0:  # already dismissed: the pop removes the route at once
        states = [(0.0, v0, predictive_back_commit(v0, 1.0, held[:2], height))]
    elif end == "commit":  # reverse(from: 1.0): the whole 450 ms whatever the progress was
        states = [(t, v, predictive_back_commit(v, 1.0 - v0, held[:2], height))
                  for t, v in _controller_rows(1.0, 0.0, FADE_FORWARDS_DURATION_S, dt)]
    else:  # forward() from where it is; the touch offsets are gone, so the y shift is 0
        states = [(t, v, predictive_back_gesture(v, 0.0, width, right_edge))
                  for t, v in _controller_rows(v0, 1.0, FADE_FORWARDS_DURATION_S, dt)]
    return [(t * 1000.0, v) + placed(state, page[0], page[1]) + _IDENTITY for t, v, state in states]


def cmd_androidroute(a):
    out(android_route_rows(not a.reverse, a.width, a.dt_ms / 1000.0, a.start), ANDROID_ROUTE_HEADER)
    info("# top_*: the pushed or popped page, bottom_*: the page below. x, y: the page's top left corner (lp), "
         "opacity of the whole page; scale and radius stay 1 and 0. Behind the bottom page: the surface color.")


def cmd_predictiveback(a):
    end = "commit" if a.commit else "cancel" if a.cancel else None
    out(predictive_back_rows(a.width, a.height, a.progress, a.touch_dy, a.edge == "right", end, a.dt_ms / 1000.0),
        ANDROID_ROUTE_HEADER)
    info(f"# x shift {a.width / PREDICTIVE_DIVISION_FACTOR - PREDICTIVE_MARGIN:g} lp, y shift "
         f"{predictive_back_y_shift(a.touch_dy, a.height):.4f} lp (max. "
         f"{a.height / PREDICTIVE_DIVISION_FACTOR - PREDICTIVE_MARGIN:g}); x, y: the page's top left corner on the "
         "screen, radius in the page's own (unscaled) lp. The system decides between commit and cancel.")


def _selftest_android_route(check):
    e = EASE_IN_OUT_CUBIC_EMPHASIZED
    check("easeInOutCubicEmphasized(0.166666) ~ 0.4", abs(e.transform(0.166666) - 0.4) < 2e-3)
    rr = android_route_rows(True, 430.0, 0.001)
    check("Android push: 450 ms, top from +25 % and transparent to 0 and opaque",
          len(rr) == 451 and rr[0][2] == 107.5 and rr[0][5] == 0.0 and rr[-1][2] == 0.0 and rr[-1][5] == 1.0)
    check("Android push: bottom page gone after a quarter, ends at -25 %", rr[113][10] == 0.0 and rr[-1][7] == -107.5)
    rr = android_route_rows(False, 430.0, 0.001)
    check("Android pop: top fades within a quarter and ends at +25 %, bottom back in place",
          rr[113][5] == 0.0 and rr[-1][2] == 107.5 and rr[-1][7] == 0.0 and rr[-1][10] == 1.0)
    row = predictive_back_rows(430.0, 932.0, 1.0, 0.0, False, None, 0.001)[0]
    check("Predictive back at progress 1: scale 0.9, radius 32, x shift 13.5 inside the scale",
          abs(row[4] - 0.9) < 1e-12 and row[6] == 32.0 and abs(row[2] - (215 + 0.9 * (13.5 - 215))) < 1e-9)
    check("Predictive back: y shift limited to height/20 - 8",
          abs(predictive_back_y_shift(5000.0, 932.0) - 38.6) < 1e-12
          and abs(predictive_back_y_shift(-5000.0, 932.0) + 38.6) < 1e-12)
    rr = predictive_back_rows(430.0, 932.0, 0.5, 100.0, False, "commit", 0.001)
    held = predictive_back_rows(430.0, 932.0, 0.5, 100.0, False, None, 0.001)[0]
    check("Predictive back commit: starts where the gesture held the page", rr[0][2:7] == held[2:7])
    check("Predictive back commit: invisible after 400 ms, full size at x = height/10 after 450 ms",
          len(rr) == 451 and rr[400][5] == 0.0 and rr[399][5] > 0.0 and rr[-1][4] == 1.0 and abs(rr[-1][2] - 93.2) < 1e-9)
    rr = predictive_back_rows(430.0, 932.0, 0.5, 100.0, False, "cancel", 0.001)
    check("Predictive back cancel: 225 ms from progress 0.5, back in place, y shift dropped at once",
          len(rr) == 226 and abs(rr[0][3] - 932 / 2 * (1 - rr[0][4])) < 1e-9
          and rr[-1][2:7] == (0.0, 0.0, 1.0, 1.0, 0.0))


def cmd_selftest(_a):
    ok = True

    def check(name, cond, detail=""):
        nonlocal ok
        ok &= bool(cond)
        info(f"{'OK  ' if cond else 'FAIL'} {name} {detail}")

    # Spring
    s = DEFAULT_SPRING
    check("Default spring is overdamped", s.damping ** 2 - 4 * s.mass * s.stiffness > 0, f"c={s.damping:.4f}")
    # Fling inside the range: settles within the range
    rows, _ = run_ballistic(0, 0, 50000, 3000, 0.001)
    fr = FrictionSimulation(FRICTION_DRAG, 0, 3000)
    check("Fling 3000 ends (isDone)", rows[-1][3] == "friction" and rows[-1][0] < 10, f"t={rows[-1][0]:.3f}s")
    check("Fling distance ~ v/ln(1/0.135)", abs(fr.final_x - 3000 / -math.log(0.135)) < 1e-9, f"{fr.final_x:.2f}")
    # Fling past the edge -> spring -> ends exactly at max
    rows, sim = run_ballistic(4900, 0, 5000, 3000, 0.001)
    check("Fling past the edge ends exactly at max", rows[-1][1] == 5000.0, f"x={rows[-1][1]}")
    check("Transition to spring", math.isfinite(sim._spring_time) and any(r[3] == "spring" for r in rows))
    check("Overshoot > 0", max(r[1] for r in rows) > 5000.0, f"max={max(r[1] for r in rows):.2f}")
    # Release from overscroll
    rows, _ = run_ballistic(-120, 0, 5000, 0, 0.001)
    check("Release ends exactly at min", rows[-1][1] == 0.0, f"t={rows[-1][0]*1000:.0f} ms")
    check("Release without overshoot (overdamped)", all(r[1] <= 0.0 for r in rows))
    # No ballistic at rest
    check("No ballistic at v=0 within the range", create_ballistic(100, 0, 5000, 0.0) is None)
    # Overdrag friction
    g = 0.52 * (1 - 100 / 932) ** 2
    check("Friction 0.52*(1-100/932)^2 at 100 lp overscroll", abs(apply_physics_to_user_offset(-100, 0, 5000, 932, 1.0) - g) < 1e-12)
    check("Pitfall: first event past the edge is almost 1:1", apply_physics_to_user_offset(-0.1, 0, 5000, 932, 5.0) > 4.7)
    check("No friction within the range", apply_physics_to_user_offset(10, 0, 5000, 932, 5.0) == 5.0)
    # Curves
    check("fastEaseInToSlowEaseOut(0.198) ~ 0.541", abs(FAST_EASE_IN_TO_SLOW_EASE_OUT.transform(0.198) - 0.541) < 2e-3)
    rr = _route_rows(True, 0.001)
    check("Route forward ends at 0/-1/3", rr[-1][2] == 0.0 and abs(rr[-1][3] + 1 / 3) < 1e-12)
    rr = _route_rows(False, 0.001)
    check("Route reverse ends at 1/0", rr[-1][2] == 1.0 and rr[-1][3] == 0.0)
    # Back swipe
    check("Back swipe 200/430 v=500 -> complete", backswipe_decision(430, 200, 500)[2] is False)
    check("Back swipe 100/430 v=0 -> cancel", backswipe_decision(430, 100, 0)[2] is True)
    check("Back swipe 300/430 v=-500 -> cancel", backswipe_decision(430, 300, -500)[2] is True)
    # Tracker
    smp = [(i * 0.008, i * 10.0) for i in range(10)]
    check("iOS tracker, constant motion 1250 lp/s", abs(ios_velocity_estimate(smp)[0] - 1250) < 1e-6)
    check("LSQ tracker, constant motion 1250 lp/s", abs(lsq_velocity_estimate(smp)[0] - 1250) < 1e-6)
    check("Fling v is clamped", gesture_fling_velocity(-20000, -100) == 8000.0)
    _selftest_fast(check)
    _selftest_clamping(check)
    _selftest_android_route(check)
    info("SELFTEST " + ("PASSED" if ok else "FAILED"))
    sys.exit(0 if ok else 1)


def _add_clamping_commands(sub):
    def scroll(sp):
        sp.add_argument("--min", type=float, default=0.0, help="minScrollExtent (lp)")
        sp.add_argument("--max", type=float, default=5000.0, help="maxScrollExtent = content height - viewport (lp)")
        sp.add_argument("--viewport", type=float, default=932.0, help="viewportDimension (lp)")
        sp.add_argument("--dpr", type=float, default=3.0, help="devicePixelRatio (tolerances)")

    sp = sub.add_parser("clamping-fling", help="Android: ClampingScrollSimulation, the edge and the stretch it leaves")
    scroll(sp)
    sp.add_argument("--pixels", type=float, default=0.0)
    sp.add_argument("--velocity", type=float, default=3000.0, help="Scroll velocity lp/s (positive = pixels grows)")
    sp.add_argument("--dt-ms", type=float, default=1.0, help="Frame interval ms")
    sp.add_argument("--raw", action="store_true", help="Without the recognizer's min/max fling rules")
    sp.set_defaults(fn=cmd_clamping_fling)

    sp = sub.add_parser("clamping-drag", help="Android: drag (also into an edge), then lift: pixels and stretch")
    scroll(sp)
    sp.add_argument("--pixels", type=float, default=None, help="Start position (default = --min)")
    sp.add_argument("--drag", default="0:300", help="Finger positions a:b[:c...] in lp, positive = down")
    sp.add_argument("--finger-speed", type=float, default=600.0, help="lp/s")
    sp.add_argument("--event-hz", type=float, default=120.0, help="Touch event rate; one frame follows each event")
    sp.add_argument("--slop", action="store_true", help="Swallow kTouchSlop 18 lp first (only if the gesture arena has competitors)")
    sp.add_argument("--lift-delay-ms", type=float, default=0.0, help="Time between the last move and the lift")
    sp.add_argument("--dt-ms", type=float, default=0.0, help="Frame interval after the lift (default: the event interval)")
    sp.set_defaults(fn=cmd_clamping_drag)

    sp = sub.add_parser("stretch", help="Android: the stretch overscroll over time, after a pull or an impact")
    sp.add_argument("--pull", type=float, default=-200.0, help="Total overscroll of a drag in lp (negative = at the top edge)")
    sp.add_argument("--viewport", type=float, default=932.0, help="viewportDimension (lp)")
    sp.add_argument("--release-velocity", type=float, default=0.0, help="Finger velocity at the lift, lp/s (positive = down)")
    sp.add_argument("--impact", type=float, default=None,
                    help="Instead of a pull: a fling hits the edge with this scroll velocity (lp/s, positive = bottom edge)")
    sp.add_argument("--dt-ms", type=float, default=1.0, help="Frame interval ms")
    sp.set_defaults(fn=cmd_stretch)


def main():
    p = argparse.ArgumentParser(description=__doc__, formatter_class=argparse.RawDescriptionHelpFormatter)
    sub = p.add_subparsers(dest="cmd", required=True)

    def common_scroll(sp):
        sp.add_argument("--min", type=float, default=0.0, help="minScrollExtent (lp)")
        sp.add_argument("--max", type=float, default=5000.0, help="maxScrollExtent = content height - viewport (lp)")
        sp.add_argument("--viewport", type=float, default=932.0, help="viewportDimension (lp)")
        sp.add_argument("--rate", choices=["normal", "fast"], default="normal", help="ScrollDecelerationRate (iOS=normal)")

    sp = sub.add_parser("overdrag", help="Drag the finger past the edge: finger distance -> pixels")
    common_scroll(sp)
    sp.add_argument("--pixels", type=float, default=None, help="Start position (default = --min)")
    sp.add_argument("--drag", default="0:300", help="Finger positions a:b[:c...] in lp, positive = down")
    sp.add_argument("--finger-speed", type=float, default=600.0, help="lp/s")
    sp.add_argument("--event-hz", type=float, default=120.0, help="Touch event rate")
    sp.add_argument("--slop", action="store_true", help="Swallow kTouchSlop 18 lp first (only if the gesture arena has competitors)")
    sp.add_argument("--no-threshold", action="store_true", help="Disable dragStartDistanceMotionThreshold 3.5")
    sp.set_defaults(fn=cmd_overdrag)

    for name, fn, vdef in (("fling", cmd_fling, 3000.0), ("release", cmd_release, 0.0)):
        sp = sub.add_parser(name, help="BouncingScrollSimulation until isDone")
        common_scroll(sp)
        sp.add_argument("--pixels", type=float, default=0.0 if name == "fling" else -120.0)
        sp.add_argument("--velocity", type=float, default=vdef, help="Scroll velocity lp/s (positive = pixels grows)")
        sp.add_argument("--dt-ms", type=float, default=1.0, help="Sampling interval ms")
        sp.add_argument("--dpr", type=float, default=3.0, help="devicePixelRatio (affects tolerances!)")
        sp.add_argument("--carried", type=float, default=0.0, help="Velocity of the running ballistic when tapped (momentum)")
        sp.add_argument("--raw", action="store_true", help="Without the recognizer's min/max fling rules")
        sp.set_defaults(fn=fn)

    sp = sub.add_parser("route", help="CupertinoPageTransition Push/Pop")
    g = sp.add_mutually_exclusive_group()
    g.add_argument("--forward", action="store_true", default=True)
    g.add_argument("--reverse", action="store_true")
    sp.add_argument("--dt-ms", type=float, default=1.0)
    sp.set_defaults(fn=cmd_route)

    sp = sub.add_parser("backswipe", help="Release the back gesture: decision + animation")
    sp.add_argument("--width", type=float, default=430.0)
    sp.add_argument("--release-x", type=float, default=200.0, help="Offset of the top page at release (lp)")
    sp.add_argument("--velocity", type=float, default=500.0, help="Finger lp/s, positive = to the right")
    sp.add_argument("--dt-ms", type=float, default=1.0)
    sp.add_argument("--raw", action="store_true", help="Without the isFlingGesture rule (|v|>50, distance>18)")
    sp.add_argument("--fling-offset", type=float, default=None,
                    help="VelocityEstimate.offset.dx (finger distance in the LSQ window <=100 ms); default = --release-x")
    sp.set_defaults(fn=cmd_backswipe)

    _add_clamping_commands(sub)

    sp = sub.add_parser("velocity", help="Fling velocity from touch samples (iOS tracker and LSQ)")
    sp.add_argument("--samples", required=True, help="t_ms:pos,t_ms:pos,...")
    sp.set_defaults(fn=cmd_velocity)

    sp = sub.add_parser("androidroute", help="MaterialPageRoute on Android: push/pop (FadeForwards)")
    g = sp.add_mutually_exclusive_group()
    g.add_argument("--forward", action="store_true", default=True)
    g.add_argument("--reverse", action="store_true")
    sp.add_argument("--width", type=float, default=430.0)
    sp.add_argument("--start", type=float, default=None,
                    help="with --reverse: a pop during the push, from this controller value")
    sp.add_argument("--dt-ms", type=float, default=1.0)
    sp.set_defaults(fn=cmd_androidroute)

    sp = sub.add_parser("predictiveback", help="Android's back gesture on a MaterialPageRoute: state, commit, cancel")
    sp.add_argument("--width", type=float, default=430.0, help="of the screen (lp)")
    sp.add_argument("--height", type=float, default=932.0, help="of the screen (lp)")
    sp.add_argument("--progress", type=float, default=0.5, help="the system's progress, 0..1")
    sp.add_argument("--touch-dy", type=float, default=0.0,
                    help="touch y minus touch y at the start, as the platform reports them")
    sp.add_argument("--edge", choices=["left", "right"], default="left")
    g = sp.add_mutually_exclusive_group()
    g.add_argument("--commit", action="store_true", help="the animation after the system committed the back")
    g.add_argument("--cancel", action="store_true", help="the animation after the system canceled it")
    sp.add_argument("--dt-ms", type=float, default=1.0)
    sp.set_defaults(fn=cmd_predictiveback)

    sp = sub.add_parser("selftest", help="Sanity tests")
    sp.set_defaults(fn=cmd_selftest)

    a = p.parse_args()
    a.fn(a)


if __name__ == "__main__":
    main()
