# Flutter Reference: Scrolling and Page Transitions on iOS and Android

> **Note.** This document summarizes behavior of the Flutter framework ([flutter/flutter](https://github.com/flutter/flutter), BSD-3-Clause, Copyright 2014 The Flutter Authors; see `THIRD_PARTY_NOTICES.md`). It is the reference that `flutterphysics.*`, `platformscroller.*`, `flutterroute.*`, `pagenavigator.*` and `tools/flutter_ref.py` were ported from.

Authoritative template for the Qt port. Sections 1 to 9 hold the default behavior on `TargetPlatform.iOS`, sections 10 to 16 Android scrolling, section 17 the Android page transition and section 18 trackpad scrolling on macOS, each without customization.

## Version and source

- **Flutter 3.41.7, stable channel**. Tag `3.41.7`, framework commit `cc0734ac716fbb8b90f3f9db8020958b1553afa7` from 2026-04-15. Engine hash `7a53c052bc4b472cf780b199087e1368e4a9aa8c`, Dart 3.11.5.
- Source: a clean local checkout of the Flutter SDK (`git describe` = `3.41.7`). All paths below are relative to `packages/flutter/lib/src/`. Line numbers refer to this commit.
- They can be cross-checked online at `https://raw.githubusercontent.com/flutter/flutter/3.41.7/packages/flutter/lib/src/<path>`.
- The Python script `tools/flutter_ref.py` was verified with `flutter test` against the real SDK classes (see the end of this document). The maximum deviation is 5e-7 lp, which is only the rounding of the CSV output.

Units: lp = logical pixels, time in s (CSV: ms), velocity in lp/s. `pixels` follows the Flutter convention: 0 = start of content, larger = scrolled further down, negative = overscroll at the top.

---

## 1. Which physics apply on iOS

```
// widgets/scroll_configuration.dart:216, 227-228, 247
velocityTracker = IOSScrollViewFlingVelocityTracker
physics         = BouncingScrollPhysics(decelerationRate: normal, parent: RangeMaintainingScrollPhysics())
```
`fast` (desktop/macOS) is not relevant for iOS. The `fast` values are listed only for completeness; the port uses them for a trackpad's scroll (section 18).

## 2. Constants (all sourced)

| Name | Value | Source |
|---|---|---|
| kTouchSlop | 18.0 lp | gestures/constants.dart:65 |
| kPressTimeout | **100 ms** (tap down of a tap recognizer while the arena is undecided, section 7.1) | gestures/constants.dart:14; tap.dart:212 |
| kMinFlingVelocity | 50.0 lp/s | gestures/constants.dart:90 |
| kMaxFlingVelocity | 8000.0 lp/s | gestures/constants.dart:95 |
| Bouncing.minFlingVelocity | kMinFlingVelocity·2 = **100 lp/s** | widgets/scroll_physics.dart:777 |
| Bouncing.maxFlingVelocity (normal) | super → kMaxFlingVelocity = **8000 lp/s** (fast: 64000) | scroll_physics.dart:804-807, 472 |
| minFlingDistance | kTouchSlop = 18 lp | scroll_physics.dart:457 |
| dragStartDistanceMotionThreshold | **3.5 lp** | scroll_physics.dart:801 |
| frictionFactor base | **0.52** normal (0.26 fast) | scroll_physics.dart:701-707 |
| carriedMomentum | sign·min(0.000816·\|v\|^1.967, 40000) | scroll_physics.dart:793-796 |
| Default spring | mass 0.5, stiffness 100, ratio 1.1 → damping 15.5563 (overdamped) | scroll_physics.dart:411-415; physics/spring_simulation.dart:40-44 |
| Spring (fast) | mass 0.3, stiffness 75, ratio 1.3 | scroll_physics.dart:813 |
| Tolerance | velocity = 1/(0.050·dpr), distance = 1/dpr (dpr 3: 6.667 lp/s, 0.333 lp) | scroll_physics.dart:439-445 |
| constantDeceleration | 0 normal (1400 fast) | scroll_physics.dart:764-767 |
| FrictionSimulation drag | **0.135** per s (UIScrollView .normal 0.998/ms) | widgets/scroll_simulation.dart:50-53 |
| maxSpringTransferVelocity | 5000 lp/s | scroll_simulation.dart:81 |
| momentumRetainStationaryDurationThreshold | 20 ms | widgets/scroll_activity.dart:302 |
| momentumRetainVelocityThresholdFactor | 0.5 | scroll_activity.dart:310 |
| motionStoppedDurationThreshold | 50 ms | scroll_activity.dart:315 |
| _bigThresholdBreakDistance | 24 lp | scroll_activity.dart:319 |
| Tracker: iOS sample buffer | 20 | gestures/velocity_tracker.dart:303 |
| Tracker: _assumePointerMoveStoppedMilliseconds | 40 ms | velocity_tracker.dart:142 |
| Tracker LSQ: window, degree, min. samples | 100 ms, 2, 3 | velocity_tracker.dart:143-145, 236-237 |
| Default simulation tolerance | 1e-3 | physics/tolerance.dart:20 |
| precisionErrorTolerance | 1e-10 | foundation/constants.dart:71 |
| kTransitionDuration (push and pop) | **500 ms** | cupertino/route.dart:155; widgets/routes.dart:148 |
| Parallax of the lower page | Offset(-1/3, 0) | route.dart:68-71 |
| Page transition barrier color | Color(0x18000000) (alpha 24/255 = 9.41 %) | route.dart:48, 161 |
| Barrier curve | Curves.ease | widgets/routes.dart:1872, 2306-2313 |
| Edge shadow | gradient from Color(0x04000000) to transparent, 5 % of page width | route.dart:921-927, 1066 |
| _kBackGestureWidth | **20 lp** (or the left safe-area padding, if larger) | route.dart:31, 795-805 |
| _kMinFlingVelocity (back gesture) | **1.0 screen widths/s** | route.dart:32 |
| _kDroppedSwipePageAnimationDuration | **350 ms** (fixed) | route.dart:35, 880, 893 |
| Curve after release | Curves.fastEaseInToSlowEaseOut | route.dart:856 |
| Curves.linearToEaseOut | Cubic(0.35, 0.91, 0.33, 0.97) | animation/curves.dart:1630 |
| Curves.easeInToLinear | Cubic(0.67, 0.03, 0.65, 0.09) | curves.dart:1527 |
| Curves.ease | Cubic(0.25, 0.1, 0.25, 1.0) | curves.dart:1513 |
| Curves.fastEaseInToSlowEaseOut | ThreePointCubic((0.056,0.024),(0.108,0.3085),(0.198,0.541),(0.3655,1.0),(0.5465,0.989)) | curves.dart:1500-1506 |
| Cubic error bound (bisection) | 0.001 | curves.dart:396 |

**Differs from older versions.** In older Flutter versions, the duration after releasing the back gesture was computed via `lerp` (`_kMaxDroppedSwipePageForwardAnimationTime` 800 ms / `_kMaxPageBackAnimationTime` 300 ms) and the curve was linearToEaseOut. In 3.41.7 both are gone: the duration is **always 350 ms**, the curve is `fastEaseInToSlowEaseOut`, and the duration does not depend on the remaining distance (route.dart:877-896). The primary push curve is now also `fastEaseInToSlowEaseOut` instead of linearToEaseOut (route.dart:533-537).

---

## 3. Dragging and overscroll friction

### 3.1 Drag start
```
// gestures/monodrag.dart:704-710, 738-744, 805-808   (DragStartBehavior.start, default in Scrollable)
// The recognizer is accepted when |distance since down| > kTouchSlop (18 lp)
//   OR the gesture arena lets it win immediately (sole participant -> start already on down!).
// When accepted via the threshold, the entire distance accumulated so far is DISCARDED (_initialPosition += delta).
```
After that, every update goes through `ScrollDragController.update` (scroll_activity.dart:397-416):
```
offset = primaryDelta                       // finger delta, positive = finger moving down
if offset != 0: lastNonStationaryTs = ts
_maybeLoseMomentum(offset, ts)              // :334-342  (offset==0 and >20 ms stationary -> momentum lost)
offset = _adjustForScrollStartThreshold(...)// :350-394
   // _offsetSinceLastStop starts at 0.0 (threshold 3.5 active)
   offset==0: if ts-lastNonStationary > 50 ms -> re-arm threshold; return 0
   else:  sum += offset
          |sum| <= 3.5 -> return 0                         // nothing moves
          threshold broken: |offset| > 24 ? offset          // "deliberate fling"
                                          : sign·min(3.5/3, |offset|)   // max. 1.1667 lp in the first step
if offset != 0: position.applyUserOffset(offset)
```
```
// widgets/scroll_position_with_single_context.dart:129-132
applyUserOffset(delta): pixels = pixels - physics.applyPhysicsToUserOffset(position, delta)
```

### 3.2 applyPhysicsToUserOffset (scroll_physics.dart:701-748)
```
frictionFactor(f) = (1 - f)^2 · 0.52                                   // :701-707
applyPhysicsToUserOffset(pos, offset):
  if !outOfRange(pos): return offset                                   // :714-716  (1:1 within range)
  pastStart = max(min - pixels, 0); pastEnd = max(pixels - max, 0)
  past      = max(pastStart, pastEnd)
  easing    = (pastStart>0 && offset<0) || (pastEnd>0 && offset>0)     // back toward content
  friction  = easing ? frictionFactor((past - |offset|)/viewportDimension)
                     : frictionFactor(past/viewportDimension)          // :724-727
  return sign(offset) · _applyFriction(past, |offset|, friction)
_applyFriction(extentOutside, absDelta, gamma):                        // :736-748
  total = 0
  if extentOutside > 0:
     deltaToLimit = extentOutside / gamma
     if absDelta < deltaToLimit: return absDelta·gamma
     total += extentOutside; absDelta -= deltaToLimit
  return total + absDelta
applyBoundaryConditions(...) = 0.0                                     // :751  (never hard-clamped)
```
Source lines:
```dart
// scroll_physics.dart:701-707
double frictionFactor(double overscrollFraction) {
  return math.pow(1 - overscrollFraction, 2) *
      switch (decelerationRate) { ScrollDecelerationRate.fast => 0.26, ScrollDecelerationRate.normal => 0.52, };
}
// scroll_physics.dart:724-727
final double friction = easing
    ? frictionFactor((overscrollPast - offset.abs()) / position.viewportDimension)
    : frictionFactor(overscrollPast / position.viewportDimension);
```
**Details**
- Friction is applied **incrementally per touch event**, using the state before the event. The result therefore depends on event rate and step size. At 120 Hz and 600 lp/s, 300 lp of finger travel yields 133.85 lp of overscroll (viewport 932, with start threshold).
- **Crossing the edge:** If `pixels` is still within range before the event, the whole delta is applied 1:1, including the part beyond the edge.
- **Small overshoot (quirk of `_applyFriction`):** If `|delta| ≥ past/gamma`, only the part up to `past` is damped; the rest is applied 1:1. While overscroll is still small, a single event therefore acts almost undamped. Example: past 0.1 and delta 5 give 4.9 lp. When dragging against the friction, this branch is practically only reached at the very beginning. When pushing back (easing), it ensures that the distance past the edge runs 1:1 again.
- When pushing back (easing), friction is computed with `past - |offset|` and is therefore smaller, i.e. the factor is closer to 0.52.
- `viewportDimension` is the viewport extent in the scroll direction.

## 4. Release: fling velocity

### 4.1 iOS velocity tracker (gestures/velocity_tracker.dart:295-397)
```
addPosition(t, pos): ring buffer of 20 samples; reset stopwatch (wall clock!)          // :308-323
velAt(k): pair (idx+k-1 -> idx+k), (Δpos)·1000/(Δt_us/1000)   (Δt=0 -> 0)              // :328-345
getVelocityEstimate():
  if stopwatch since last sample > 40 ms: v = 0                                       // :350-358
  v = 0.6·velAt(-2) + 0.35·velAt(-1) + 0.05·velAt(0)                                  // :366-369
      // 60 % weight on the OLDEST of the last three pairs, only 5 % on the newest
  offset = newest.pos - oldest_nonnull.pos   (over up to 20 samples, no time window)  // :371-395
```
Samples come from PointerDown and PointerMove, not from PointerUp (gestures/monodrag.dart:654-667). For scroll gestures the position of the up event is not used.

### 4.2 Recognizer rules (gestures/monodrag.dart:942-962)
```
isFling = |v| > minFlingVelocity (100) && |offset| > minFlingDistance (18)
if !isFling: velocity = 0
else:        velocity = clamp(v, -8000, +8000)
```
### 4.3 ScrollDragController.end (scroll_activity.dart:419-442)
```
velocity = -primaryVelocity                // sign: finger moving up -> pixels increase
if retainMomentum && sign(velocity)==sign(carried) && |velocity| > 0.5·|carried|:
     velocity += carried                    // AFTER clamping -> can clearly exceed 8000
goBallistic(velocity)
```
`carried = carriedMomentum(heldPreviousVelocity)` (scroll_position_with_single_context.dart:257, 269). This is the velocity of the running ballistic activity at the moment the finger touched down again. Examples: carried(3000) = 5639, carried(8000) = 38821 (upper bound 40000).

### 4.4 When a ballistic activity starts at all (scroll_physics.dart:754-771)
```
if |velocity| >= tolerance.velocity (6.667 at dpr 3) || outOfRange: BouncingScrollSimulation(...)
else: idle (no animation; position stays where it is)
```

## 5. BouncingScrollSimulation (widgets/scroll_simulation.dart:34-126)

```
if position < leading:  spring(position -> leading, v);  springTime = -inf    // :43-45
elif position > trailing: spring(position -> trailing, v); springTime = -inf  // :46-48
else:
  friction = FrictionSimulation(0.135, position, v)                           // :52-57
  if v > 0 && friction.finalX > trailing:
       springTime = friction.timeAtX(trailing)
       spring(trailing -> trailing, min(friction.dx(springTime), 5000))       // :59-65
  elif v < 0 && friction.finalX < leading:
       springTime = friction.timeAtX(leading)
       spring(leading -> leading, min(friction.dx(springTime), 5000))         // :66-72
  else springTime = +inf
x(t)  = t > springTime ? spring.x(t - springTime) : friction.x(t)             // :107-120
isDone(t) likewise; the ballistic tolerance is passed to both sub-simulations (:116)
```
**Detail:** `math.min(dx, 5000)` only limits positive velocities. At the top edge (v < 0) the spring velocity is **not** limited (:70). At −8000 lp/s from pixels 100, −7799.75 lp/s goes into the spring.

### 5.1 FrictionSimulation (physics/friction_simulation.dart:40-160)
```
D = 0.135, lnD = ln(0.135) = -2.00248
x(t)   = x0 + v·D^t/lnD - v/lnD                 (constantDeceleration = 0)      // :117-126
dx(t)  = v·D^t                                                               // :128-134
finalX = x0 - v/lnD   (≈ x0 + 0.49938·v)                                     // :137-142
timeAtX(x): Newton, initial value 0, 10 iterations; outside [x0, finalX] -> inf  // :147-155
isDone(t) = |dx(t)| < tolerance.velocity                                     // :157-160
```
**Details**
- The constructor determines `_finalTime` via Newton on dx = 0 (:51-57). Without constant deceleration, dx has no root. Each of the 10 iterations therefore adds 1/|lnD|, giving `_finalTime = 4.99381 s`. After that, `x()` immediately returns finalX and `dx()` returns 0. At dpr 3 this is practically never reached because isDone triggers first (8000 lp/s → isDone after approx. 3.54 s). Port and original behave identically here.
- If the fling ends within range, the position stops where it is at isDone. It does **not** jump to finalX: at v = 3000 it ends at 1494.81 instead of 1498.14, after 3051 ms.

### 5.2 Spring (physics/spring_simulation.dart)
```
withDampingRatio: damping = ratio·2·sqrt(mass·stiffness)                       // :40-44
Solution type by c²-4mk:  >0 overdamped, <0 underdamped, =0 critical           // :291-295
overdamped (default: c=15.5563, r1=-22.0371, r2=-9.0756):                       // :330-357
  d0 = start-end; c2 = (v - r1·d0)/(r2-r1); c1 = d0 - c2
  x(t) = end + c1·e^(r1 t) + c2·e^(r2 t);  dx = c1 r1 e^(r1 t) + c2 r2 e^(r2 t)
underdamped: w = sqrt(4mk-c²)/(2m), r = -c/(2m), c1 = d0, c2 = (v - r d0)/w     // :362-393
  x = e^(rt)(c1 cos wt + c2 sin wt)
critical: r = -c/(2m), c1 = d0, c2 = v - r d0, x = (c1 + c2 t) e^(rt)          // :303-324
isDone(t) = |x(t)-end| < tol.distance && |dx(t)| < tol.velocity                // :259-262
ScrollSpringSimulation.x(t) = isDone(t) ? end : ...                            // :280  (snaps exactly)
```
The default spring is overdamped, so springing back does **not** overshoot (−120 lp → 0 in 708 ms at dpr 3). A fling past the edge, in contrast, produces exactly one bulge (example: v 3000 from 4900 → max. 5068.26, done after 748 ms).

### 5.3 Animation loop
```
// widgets/scroll_activity.dart:596-643, animation/animation_controller.dart:941-955
per frame: t = frame time - time of first frame (first tick: t = 0)
           pixels = sim.x(t); if sim.isDone(t): stop -> goBallistic(0.0)
goBallistic(0): out of range -> new spring, otherwise idle
```

## 6. Page transition: CupertinoPageRoute

### 6.1 Push/pop (cupertino/route.dart:531-573, widgets/routes.dart:148, 232-242)
A single AnimationController runs linearly: push `forward()` 0→1, pop `reverse()` 1→0, 500 ms each. The lower page uses the same controller as its `secondaryAnimation`.
```
Push (forward):
  top.dx    = 1 - fastEaseInToSlowEaseOut(v)          // fraction of page width; :533-537, :62-65
  bottom.dx = -1/3 · linearToEaseOut(v)               // :538-542, :68-71
Pop (reverse):
  top.dx    = 1 - flipped(fastEaseInToSlowEaseOut)(v) // flipped(c)(t) = 1 - c(1-t); curves.dart:1230-1240
  bottom.dx = -1/3 · easeInToLinear(v)
Shadow (both directions, no reverseCurve):  s = linearToEaseOut(v)           // :543-546, :554-556
  gradient at the left edge of the top page, extending outward to the left,
  width 0.05·page width, from (0,0,0, 4/255·s) to transparent                // :921-927, :1036-1090
Barrier (above the lower page, below the top page):
  color black, alpha = 0x18/255 · ease(v)                                     // routes.dart:2306-2313, 1872
```
Source lines:
```dart
// route.dart:533-542
_primaryPositionCurve = CurvedAnimation(parent: widget.primaryRouteAnimation,
  curve: Curves.fastEaseInToSlowEaseOut, reverseCurve: Curves.fastEaseInToSlowEaseOut.flipped);
_secondaryPositionCurve = CurvedAnimation(parent: widget.secondaryRouteAnimation,
  curve: Curves.linearToEaseOut, reverseCurve: Curves.easeInToLinear);
```
**Details**
- `CurvedAnimation` remembers the curve direction from the start of a movement until an end is reached (animation/animations.dart:419-425). If an animation is reversed midway, the old curve stays active.
- `Cubic` is evaluated by bisection with an error bound of 0.001 in x (curves.dart:396-421). This produces tiny steps; e.g. the barrier alpha is identical in two consecutive ms. For exact parity with Flutter, port this bisection instead of using an exact Bézier solver.
- With a HeroController (CupertinoApp/MaterialApp), the new page is offstage in the first frame after the push (widgets/heroes.dart:942, 962). The animation becomes visible only from the second frame.
- MaterialPageRoute on iOS also uses the same transition and the same 500 ms (material/page_transitions_theme.dart:741, 809), but **without a barrier** (material/page.dart:136). The 0x18 dimming exists only for CupertinoPageRoute.
- `fullscreenDialog` is a different case: the page comes in from the bottom with linearToEaseOut and there is no barrier (route.dart:161, 654-670). Not part of this reference.

### 6.2 Back swipe (route.dart:697-912)
```
Detection: Listener on a strip at the left, width max(safe-area left, 20 lp), full height   // :795-808
           only if popGestureEnabled (not the first route, no running animation, ...)      // routes.dart:1913-1936
Recognizer: HorizontalDragGestureRecognizer with the standard VelocityTracker (LSQ!) and    // :723-727
            DragStartBehavior.start, kTouchSlop 18 (only if the arena has competitors)
Start:   navigator.didStartUserGesture()  -> linearTransition = true (no curves)            // :835, :240
Update:  controller.value -= primaryDelta / page width                                      // :756, :845-847
         => top.dx = (1 - value)·width, bottom.dx = -1/3·value·width (linear), barrier ease(value)
End:     v = clamp(LSQ-v, ±8000) / width  (widths/s; 0 if |v|<=50 or |offset|<=18)          // :764; monodrag.dart:1006-1019
dragEnd(v):                                                                                // :851-912
  if !isCurrent: forward = isActive
  elif |v| >= 1.0:  forward = (v <= 0)          // movement to the right -> close the page
  else:             forward = value > 0.5       // value = 1 - displacement/width
  forward  -> controller.animateTo(1.0, 350 ms, fastEaseInToSlowEaseOut)    (cancel, page stays)
  !forward -> navigator.pop(); animateBack(0.0, 350 ms, fastEaseInToSlowEaseOut)  (page leaves)
  linearTransition stays ON until the animation completes (:899-911)
     -> even after release, top/bottom are LINEAR in value; only value follows the curve
     -> and every route ignores pointers until then, as _ModalScope's IgnorePointer follows
        userGestureInProgress (widgets/routes.dart:1155-1157, 1217-1222)
value(t) = v0 + (target - v0)·fastEaseInToSlowEaseOut(t/0.35)   (animation_controller.dart:654-672, 973-1000)
```
```dart
// route.dart:868-882
} else if (velocity.abs() >= _kMinFlingVelocity) {
  animateForward = velocity <= 0;
} else {
  animateForward = controller.value > 0.5;
}
if (animateForward) {
  controller.animateTo(1.0, duration: _kDroppedSwipePageAnimationDuration, curve: animationCurve);
```
**Details**
- A cancel event (`onCancel`) calls `dragEnd(0.0)`, so the decision is based on position only (:769-775).
- Deliberate deviation in the port: the pointers follow the gesture only while the finger moves the page and while a page that was let go settles back. Once the pop is decided, the page it uncovers takes a new finger at once, as after a pop by the back button, and the leaving page ignores pointers as its route runs in reverse (`PageNavigator::gestureHoldsPointers`; `releasedSwipeUncoversALivePage`, `backButtonUncoversALivePage` and `canceledSwipeKeepsThePageBelowOut` in tests/auto/leavingpagetest.cpp). The curves stay linear until the animation ends, as in Flutter.
- A covered route is offstage as in Flutter (the overlay builds the entries below an opaque one under `Offstage`, widgets/overlay.dart): laid out, but not painted, hit or in the semantics. The port keeps the frame `visible`, since Qt has no hidden-but-laid-out state: a Qt Quick Controls `Page` lays out its header and footer only while they are `isVisible()` (Qt 6.11.3, `QQuickPagePrivate::relayout`), so a hidden page's content grew by the header's height and a list at its end was past it (it came back 83 to 99 lp above its end). The frame gets opacity 0, which blocks its subtree in the scene graph as `visible: false` does (`QSGOpacityNode::isSubtreeBlocked`); it becomes an invisible accessibility interface, which the iOS and macOS plugins leave out with all below it; it is a tab fence; its pointer grabs are taken as Qt takes those of a hidden item; and a navigator in it is no target of the system's back (`PageNavigator::setOffstage`; tests/auto/offstagetest.cpp). Unlike Flutter's `TickerMode`, animations in a covered page are not paused, as before; what Qt pauses for a hidden item (a busy indicator of Qt's styles) now runs on.
- The threshold in px depends on the width. At a width of 430 lp it is 430 lp/s.
- The duration is fixed, even if only 2 px remain. The target is reached exactly after 350 ms.
- If `value` is already at the target, there is no animation (`animateTo` with target == value has duration 0, animation_controller.dart:669-684).
- The LSQ tracker (velocity_tracker.dart:171-246, gestures/lsq_solver.dart:106-201) fits a 2nd-degree polynomial over at most 100 ms, stopping at a gap larger than 40 ms. The velocity is the linear coefficient·1000. With fewer than 3 samples, v = 0.

---

## 7. Porting to Qt

**Required inputs**
- `viewportDimension` (height of the visible area in lp), `minScrollExtent` (usually 0), `maxScrollExtent = max(0, content height - viewport)`. Short content has `max = 0` and still bounces.
- `devicePixelRatio`, because it determines the tolerances and thus when isDone occurs and whether a ballistic activity starts at all.
- Touch samples **with event timestamps** (`QEventPoint::timestamp()` or `QTouchEvent::timestamp()`, in ms) and positions in lp. Additionally the wall-clock time since the last move, for the 40 ms rule on release.
- For page transitions: the page width and the left safe-area padding.

**Pitfalls**
1. Do **not** use Qt Flickable/ListView with their own physics: `flickDeceleration`, `maximumFlickVelocity` and `boundsBehavior` cannot reproduce this. Set `contentY` directly from the port and use `interactive: false` or a custom handler.
2. Overscroll is incremental per event. Use the raw deltas of the touch events, not deltas aggregated per frame, otherwise the curve deviates. Flutter does not resample by default (gestures/binding.dart:600, `resamplingEnabled = false`). Its iOS engine passes on at most one packet of touches per frame and holds a second one for the next (SmoothPointerDataDispatcher, shell/common/pointer_data_dispatcher.cc). The port does not: in a Qt app iOS now and then splits the step of one refresh into two moves that arrive together, and holding one back made the steps less even. Replayed with 50 recorded drags, a step's deviation from its neighbors at 1-4, 4-12 and over 12 lp per frame was 19, 12 and 13 % without holding and 29, 16 and 22 % with it, and the content was 7.5 ms further behind the finger.
3. Mind the signs: a finger delta downward is positive, `pixels -= physics(delta)`, fling velocity = −finger velocity.
4. The 3.5 lp start threshold applies at every drag start and again after 50 ms of standstill. The first step after the threshold is broken is at most 1.1667 lp, unless the delta is larger than 24.
5. kTouchSlop (18 lp) swallows the initial distance only if another recognizer competes, e.g. a tap on a list item. If the scroll recognizer is alone in the arena, the drag starts already on down. This also applies to the back swipe at the edge: in the widget test, the page followed the finger without offset.
6. iOS tracker: the weights 0.6/0.35/0.05 belong to the pairs ordered from old to new. The up position does not count. If the last move is more than 40 ms ago, v = 0. Then the recognizer rules apply: |v| > 100 and |offset| > 18, then clamp to ±8000.
7. Momentum (carried) is added **after** clamping, so a quick follow-up swipe can exceed 8000 lp/s.
8. Ballistic at rest: if |v| < tol.velocity and the position is within range, no animation starts. A fling stops at |dx| < tol.velocity, i.e. about tol.velocity/|lnD| ≈ 3.33 lp before finalX (dpr 3), and does not snap. Springs, in contrast, snap exactly onto the edge.
9. At the top edge the spring velocity is not limited to 5000; at the bottom edge it is.
10. The animation time base is the time since the **first frame** (t = 0 on the first tick). Use the time at which the frame is shown where it is known, as Flutter does (it hands its framework the display link's target time, `vsync_waiter_ios.mm` and `animator.cc`), not the wall clock at the tick: a tick delayed by other work would otherwise move an animation further and the next one less, although the frames come on the display's even grid. The port takes Qt's display link's target time on iOS and the wall clock's steps elsewhere ([0045](decisions/0045-frame-time-from-the-display-link.md)); do not assume fixed steps. Flutter's tick comes before its frame is built, so the frame after the lift shows t = 0 and the one after it has moved. The port's clock ticks after Qt took the frame, and its changes show in the next one: the frame just taken already was t = 0, so the first tick is for t = one refresh (`FrameClock::startTime`). This holds for flings, for the stretch of section 15 and for pages. With t = 0 in the first tick a list stood still for one frame at the lift, in 45 of 46 flings recorded on an iPhone, against 0 of 21 in Flutter. The steps of the frames around the lift, relative to the drag's speed (medians): Flutter 103, 100, 12, 102, 99 %; the port before 103, 98, 47, 0, 107 %; the same drags replayed with the first tick one refresh on 101, 96, 44, 100, 98 %. The short step is the finger's: it leaves between two refreshes.
11. Touching a running ballistic activity stops it (hold). Its current velocity `sim.dx(t)` serves as `heldPreviousVelocity` for carriedMomentum.
12. Curves: for exact parity, port the bisection with error bound 0.001. Qt's `Easing.Bezier` yields slightly different values. ThreePointCubic consists of two scaled cubics, split at x = 0.198.
13. During a back swipe, all positions are linear in `value` both while dragging and during the settle animation. The push/pop curves do not apply there.
14. Barrier: alpha 0x18 · ease(value), above the lower page and below the top page. Also draw the shadow at the left edge of the top page (5 % of width, outside the page).
15. Qt's iOS plugin rounds touch positions to whole points and their times to whole ms (quiview.mm:446 in Qt 6.11.3); Flutter gets both as UIKit reports them. The port takes the exact values from a recorder of its own ([decision 0028](decisions/0028-exact-touch-positions.md)). Replayed with 15 recorded finger drags at 120 Hz, the mean deviation of a step from its neighbors at 1 to 4 lp per frame was 16 % with exact positions, the same as the finger's own, and 25 % with rounded ones; above 12 lp per frame both gave 6 %. The fling velocities matched the tracker's exactly, and were up to 5.9 % off with rounded positions; one of ten flings was lost, because 18.67 lp of travel became 18 (the rule asks for more than 18).

### 7.1 Presses through to the content (`PlatformScroller.pressThrough`)

In Flutter a row's own tap recognizer joins the arena next to the scroll drag. It is told about the touch down only after a deadline, or when the arena is swept at the up:

```
// gestures/constants.dart:14
kPressTimeout = Duration(milliseconds: 100)
// gestures/tap.dart:212   BaseTapGestureRecognizer: super(deadline: kPressTimeout)
// gestures/recognizer.dart:690-691   addAllowedPointer: _timer = Timer(deadline, didExceedDeadlineWithEvent)
// gestures/tap.dart:343-345   didExceedDeadline -> _checkDown -> handleTapDown (onTapDown, the pressed look)
// gestures/tap.dart:348-355   acceptGesture: _checkDown, then _checkUp (tap down and up at once)
// gestures/tap.dart:358-368   rejectGesture: if tap down was sent -> _checkCancel (onTapCancel)
// gestures/arena.dart:157-178   sweep at the up: the first member still in the arena wins, the rest are rejected
// gestures/binding.dart:532   the up event sweeps the arena
```

The port in `pressThrough` mode:
- **A press where nothing takes it.** In Flutter the scroll drag is alone in the arena at the touch down when no recognizer lies under the finger, and it wins at once (gestures/arena.dart, `_tryToResolveArena` and `_resolveByDefault`): nothing of the travel is dropped. The scroller decides the same at the touch down. The drag is alone when no visible and enabled item of the list under the finger accepts touch or mouse buttons or has an enabled pointer handler (Qt's own conditions for who is offered a press, `QQuickDeliveryAgentPrivate::eventTargets` and `pointerTargets` in qquickdeliveryagent.cpp, Qt 6.11.3), and no ancestor of the list filters its children's events or has a pointer handler. An ancestor's HoverHandler or WheelHandler does not count, and a Text counts only on a link (`QQuickText::mousePressEvent`). The content then never sees the touch. A filtering ancestor that takes touches only in places says where (`PressRival`, pressrival_p.h), as PageNavigator does for its edge strip. Everything below is for the other presses.
- A touch press that reaches the scroller is held for `kPressTimeoutMs` (100, `flutterphysics.h`), then given to the content's items, which may grab it. If the finger lifts first, the press is given at once and the up follows it, like `acceptGesture` after the sweep sending tap down and tap up together. If the drag wins first, the content never sees the touch: no tap down, so no tap cancel.
- If the drag wins after the press reached the content, the content's grabber gets Qt's ungrab: a Button sends `canceled()` and no `clicked()`, like `rejectGesture` sending `onTapCancel`.
- The arena is the one in section 3.1: the content's recognizers give up beyond the 18 lp touch slop, then the drag is alone. If nothing in the content took the press, the drag is alone at the first move.
- **One event later for a grabber.** When an item in the content holds the touch and the drag would win only because the tap gave up (the travel passed the slop, but the vertical travel did not), the scroller does not take the touch on that move. The move reaches the grabber first, and the scroller decides at the touch's next event, before Qt Quick delivers it: a grabber that keeps its grab by then (or an input handler's grab) keeps the touch; any other loses it on that event, one event later than in Flutter. If that event is the release, the grabber loses the touch before it (a Button: `canceled()`, no `clicked()`), as it would have on the move, and the drag ends at once. The arena's bookkeeping does not change: the deferred move is a sample of the velocity trackers like every move before the arena decides (Flutter's tracker gets every move from the touch down), and the drag starts at the event on which it wins, with the travel before it dropped (DragStartBehavior.start). Vertical travel past the slop still wins on its own move. This stands in for the control's own recognizer: a Qt Quick Controls Slider takes its grab for good (`keepTouchGrab`) only on the move that passes its own drag threshold (`QQuickSlider::touchEvent`, against `QQuickDeliveryAgentPrivate::dragOverThreshold` with `QStyleHints::startDragDistance` or its `touchDragThreshold`), so a fast swipe whose first move passes both slops would otherwise never reach it. A held press is not changed: while the press is held, the content has not seen the touch yet.
- **A drag handler that watches the touch.** An enabled `DragHandler` that holds a passive grab on the touch point is in the arena wherever it sits in the scene: in the content, around it, or outside the scroller's target, such as a text selection handle's touch square in the window's overlay. Qt delivers a press to the items under it from the top, each one's handlers first, so a handler above the list has its grab when the press reaches the scroller. While such a handler watches the touch, the drag is not alone at the touch down and does not win as the last member left; it wins only by its own vertical travel past the slop, or the handler takes the touch at its own threshold (`hasDragContender` in platformscroller.cpp). This is Flutter's arena, where the handle's pan recognizer competes with the scroll drag. It holds in both modes, with and without `pressThrough`. A press or a scroll on content without such a handler is not changed. A handler on an ancestor of the list (a bottom sheet's drag, a page's own scrolling) never has that grab: Qt stops delivering the press at the target that accepts it, and the scroller accepts it first; it counts as a rival of the press around the list, as before, and a list in a sheet scrolls as it did (same start move, same offsets; in Flutter the inner scrollable's vertical drag is deeper and wins the tie with the sheet's). `overlayHandleTakesItsDrag`, `overlayHandleLosesVerticalSwipe` and `sheetHandler` in tests/auto/pressthroughtest.cpp pin it.
- While the page ignores pointers (`contentIgnored`: the route is popped, or a back swipe's finger moves a page or a page settles back, ModalRoute's IgnorePointer), a press over the content stops at the scroller: it is neither held nor replayed, and neither the rows nor anything below the list get it. Scrolling under `contentIgnored` is as without `pressThrough` (only the edge strip takes the touch).
- **A tap on a slow fling (deliberate deviation).** Flutter keeps the content of a fling that began in range from the pointers until the simulation is done (`ScrollPosition.shouldIgnorePointer`, `BallisticScrollActivity`, widgets/scroll_activity.dart:660): iOS's friction (0.135 per second) is done below `Tolerance.velocity`, 1 / (0.05 · devicePixelRatio), which is 6.7 lp/s at a ratio of 3. A fling of 1000 lp/s moves less than a device pixel per frame at 120 Hz from 1.6 s and is done at 2.5 s, so for 0.9 s a tap on a list that looked still only stopped it. The port lets a press reach the rows once the fling is slower than 50 lp/s and slowing down (`PlatformScroller::contentIgnoresPointer`, `kTapThroughVelocity`): 50 lp/s is Flutter's least fling velocity, `kMinFlingVelocity` (gestures/constants.dart:90; Bouncing asks for twice that to start a fling), so a finger does not start a fling that slow; and in a reaction time of about 250 ms such a list moves at most 12.5 lp, less than the 18 lp touch slop and less than half a row, so the row under the finger is the one aimed at. The press holds the list where it is, as every touch down does. Above 50 lp/s a press only stops the fling, as before. "Slowing down" leaves out the turn of a spring beyond an edge, which is that slow for a moment only, on its way back; a bounce that comes to rest takes the press like a fling. The curves, the end of the simulations and the springs are unchanged. UIKit's own threshold was not measured. Tests: `tapOnASlowFlingReachesTheRow`, `tapOnAFastFlingOnlyStopsIt`, `tapOnANearlyRestingBounce`, `turnOfABounceIgnoresTaps`, `lateTapElsewhereLeavesTheCurve` in tests/auto/pressthroughtest.cpp.

How the scroller sees the window's events: the scrollers in this mode follow the window's pointer events through one event filter on the application, not through filters on the window. Qt runs a window's filters last installed first, and Qt Quick Controls' overlay puts a filter on the window when the window's first popup is made which, while the overlay is visible (a popup is open, or the window has any Drawer, even a closed one), delivers every touch itself and consumes it (qquickoverlay.cpp in Qt 6.11.3: the filter installed at 370, the delivery and `return true` at 632-712, the visibility at 321, 330 and 465). A scroller whose window filter was older saw no touch then: no press held, no moves followed. The application's filters run before every object's filters, and this one returns at its type check for every event that is not a touch or a mouse press, move or release. Measured by `benchmarkPointerFilter` (tests/auto/pressthroughtest.cpp): Apple M3, macOS 15.7.7, Qt 6.11.3, Release build, offscreen, the best of 15 interleaved rounds of 20000 events, five runs within 10 % of each other while the machine had a load average of about 31:

| Event | ns per event |
|---|---|
| a QEvent::User to a QObject, filter not installed | 12.5 |
| the same, filter installed | 14.0 |
| a MouseMove to an empty window, filter not installed | 64.2 |
| the same, 1 scroller on that window | 72.1 |
| the same, 20 scrollers on that window | 163.4 |
| the same, 20 scrollers on another window | 86.5 |

So the filter adds about 1.5 ns to every other event of the application, and a pointer event about 8 ns for the first scroller on its window and 5 ns for each further one (the scroller's own check, which its window filter did before); scrollers on other windows cost about 1 ns each.

What the port does differently, on purpose or for lack of an equivalent:
- **The mouse.** A mouse press reaches the content at once, without the timeout. As in Flutter, the mouse drags neither a list nor the pages of a `PageScroller` (`ScrollBehavior.dragDevices`: touch, stylus, inverted stylus, trackpad and unknown, widgets/scroll_configuration.dart:29-38, 120) and it does not stop a fling. Qt Quick's items get a stylus as a mouse event whose pointer type is `Pen` or `Eraser`, and that one drags: the port leaves out the pointer types `Generic` and `Cursor` (a puck). The back swipe in the edge strip takes the mouse in Flutter, too: its recognizer names no devices (cupertino/route.dart:723). There a mouse has a slop of 1 lp (`kPrecisePointerHitSlop`); the port keeps 18.
- **Long press.** The content's long press is counted by Qt from the replayed press, so 100 ms after the touch down, with Qt's press-and-hold interval (`QStyleHints::mousePressAndHoldInterval`), not Flutter's `kLongPressTimeout` of 500 ms (gestures/constants.dart:29). It belongs to the control and its style, not to the scroller.
- **Who decides.** Flutter's long press recognizer wins the arena when its timer fires, and a later drag no longer scrolls. In Qt only a grabber that keeps its grab (`keepTouchGrab`, `keepMouseGrab`) or an input handler's exclusive grab keeps the touch, as with Flickable.
- **An item that accepts presses and then ignores them.** The scroller sees that the item accepts touch or mouse buttons, not what it does with a press. An item with any pointer handler accepts the mouse too, even if the handler is a HoverHandler (`QQuickItemPrivate::addPointerHandler`). The list's own content item is known to do nothing with a press, so a HoverHandler or WheelHandler on the list does not count. On such an item, and on any blank spot of a list in a SwipeView, a Drawer or a Popup, the press is held and the slop is lost as on a control.
- **IgnorePointer.** Flutter's IgnorePointer over a popped page lets a press through to the page below. Here a press over the content of a page with `contentIgnored` stops at its scroller in this mode.
- **One finger at a time.** A finger that lands while another one is down is not held, and one that lands while a press is held sends that press first.

**Drag handles (`PlatformScroller.pressAtOnce`).** Flutter's reorderable lists start an item's drag from a handle with no press delay. The handle is a `Listener` whose `onPointerDown` puts the pointer into an `ImmediateMultiDragGestureRecognizer`; that recognizer accepts once the pointer moved past the hit slop in any direction:

```
// widgets/reorderable_list.dart:1336-1341   ReorderableDragStartListener.build: Listener(onPointerDown: _startDragging)
// widgets/reorderable_list.dart:1349-1351   createRecognizer: ImmediateMultiDragGestureRecognizer
// widgets/reorderable_list.dart:1353-1360   _startDragging -> SliverReorderableListState.startItemDragReorder
// widgets/reorderable_list.dart:742-762     startItemDragReorder: recognizer..onStart = _dragStart..addPointer(event)
// widgets/reorderable_list.dart:1378-1395   ReorderableDelayedDragStartListener: DelayedMultiDragGestureRecognizer (long press) instead
// gestures/multidrag.dart:242-249           MultiDragGestureRecognizer.addAllowedPointer: pointerRouter.addRoute, then gestureArena.add
// gestures/multidrag.dart:338-352           _ImmediatePointerState: accepted when pendingDelta.distance > computeHitSlop
// gestures/events.dart:2552-2563            computeHitSlop: touch kTouchSlop (18), mouse kPrecisePointerHitSlop
```

Why the handle beats the list's scroll drag, and the list never scrolls from the handle:

```
// rendering/binding.dart:661-664   hitTestInView: the render tree first, then the binding itself (the last entry)
// rendering/box.dart:2953-2954     RenderBox.hitTest: children are added before the box, so the path runs deepest first
// gestures/binding.dart:496-498    dispatchEvent: handleEvent on every entry of the path, in its order
// gestures/binding.dart:527-531    the binding (last): pointerRouter.route(down), then gestureArena.close
// rendering/proxy_box.dart:3265-3268   RenderPointerListener.handleEvent -> onPointerDown
// widgets/scrollable.dart:1030, 789-791, widgets/gesture_detector.dart:1557-1560, 1585
//                                  the Scrollable's RawGestureDetector builds a Listener that adds its VerticalDragGestureRecognizer on pointer down
// gestures/recognizer.dart:519-524 startTrackingPointer: pointerRouter.addRoute, then the arena entry
// gestures/arena.dart:121-127, 71-73   GestureArenaManager.add appends the member
// gestures/pointer_router.dart:120-145 route: routes in the order they were added (a removed route is skipped)
// gestures/monodrag.dart:697-703, 965-970, 973   the vertical drag counts only the vertical travel (sum of dy) against the slop
// gestures/arena.dart:226-239, 278-289 an accept in a closed arena rejects every other member, then accepts
```

The handle's `Listener` lies deeper than the Scrollable's, so on pointer down its recognizer adds its route and joins the arena first; the arena closes with two members and stays undecided. On each move the handle's route runs first. The handle measures the whole distance moved, the scroll drag only its vertical part, so the handle passes the slop on the same move as the scroll drag or earlier, and on that move it is first: it accepts, the scroll drag is rejected, and the list does not scroll. No 100 ms delay is involved: that deadline belongs to the row's tap recognizer, not to a drag recognizer.

The port: a finger's press that lies inside an item marked with the attached property `PlatformScroller.pressAtOnce` (visible, enabled, inside the scroller's target) is not held; it reaches the content at once, as a mouse press does, and the window filter follows the touch as before. A press beside the marked item is held as usual. No effect without `pressThrough`, and none on the mouse, whose press already goes through at once.

Text inputs need no mark. A press on a visible, enabled text input in the target (Qt Quick's `TextInput` and `TextEdit` and the types that derive from them, such as `TextField` and `TextArea` of Qt Quick Controls) goes on at once as well. UIKit's text views see a touch at once, even where their scroll view delays `touchesBegan`, and a long press there (the loupe, a word's selection) counts from the touch. Qt's `TapHandler` starts its long press timer when the press is delivered (qquicktaphandler.cpp, `QQuickTapHandler::setPressed`), so a held press made it come 100 ms late. A vertical drag that starts on the field still scrolls the list, as from a marked item that keeps no grab: under a finger the scroller counts only a text input's `keepTouchGrab`, which it sets while a long press selects (texttaps_p.h). Its `keepMouseGrab` is for a mouse's selection drag, but a `TextEdit` is made with it set, and on a `TextArea` of Qt Quick Controls it stays set through a finger's whole drag. `textFieldLongPressOnTime` and `textFieldVerticalDragScrolls` in tests/auto/pressthroughtest.cpp pin both.

Replaying the held press with its original timestamp would not help: the handler starts its own timer at delivery and does not read the event's time.

What the port does differently:
- **When the handle wins.** Flutter's handle wins at the 18 lp slop. A `MouseArea` with `preventStealing: true` takes the press at once and keeps its grab, so the scroller leaves the touch at the first move (as for any grabber that keeps its grab), and the list never scrolls from the handle even before the slop. For the user the result is the same; starting the item's drag on the press is up to the app.
- **An item that does not keep its grab.** It gets the press at once, then the scroller's rules decide as for a mouse press: the scroller steals the touch when its drag passes the slop vertically, or one event after the travel passed the slop in another direction (see above). Flutter's handle wins at the slop in any direction.
- **A list that scrolls sideways.** A Flickable in the content that can scroll horizontally needs no mark. Like the horizontal drag recognizer it has in Flutter it is in the arena from the touch down: at 18 lp of horizontal travel it wins, the held press goes to the content and the scroller leaves the touch; the vertical drag wins on its own axis only, no longer as the last member left. If one move passes both, the list in the content wins, as it lies deeper. It is recognised by what it is: a visible, enabled, interactive `QQuickFlickable` under the finger whose content with its margins is wider than it is, and whose `flickableDirection` is not `VerticalFlick`; in Flutter, too, a list whose content fits takes no drag (`shouldAcceptUserOffset`). Qt's Flickable takes a touch for itself only at the second move beyond its own threshold, so a finger with steps of 10 lp would lose it without this rule even with `pressAtOnce`. See [decision 0032](decisions/0032-sideways-lists-compete.md).
- **A list of the same direction in the content.** The outer scroller wins here. In Flutter the inner list wins, as it lies deeper.
- **Controls with their own horizontal gesture.** A Slider or an item swiped sideways inside a list needs `pressAtOnce` as well. Without it the press is held, and once the tap gives up the vertical drag is the last member left and wins, before the control has seen the touch; in Flutter the control's own horizontal drag recognizer is in the arena from the touch down and wins at its slop. `unmarkedSliderLosesFastSwipe` in tests/auto/pressthroughtest.cpp pins this. A marked Slider gets the press at once and keeps the touch from the move that passes its threshold, which reaches it before the scroller decides (`pressAtOnceSliderFollowsFastSwipe`).
- **Rows that drag sideways (`PlatformScroller.sidewaysDrag`).** A row swiped sideways keeps its grab once its horizontal travel passes 18 lp. The tap gives up on the travel's length, so on a slow swipe that drifts by a point as it reaches 18 lp sideways (on whole points |dx| 18 with |dy| from 1; on exact positions the window (sqrt(324 - dy^2), 18]) the vertical drag was left alone and won a move before the row. Marked with `sidewaysDrag`, the row is a sideways member of the arena from the press, as its `HorizontalDragGestureRecognizer` is in Flutter: on the move whose horizontal travel passes 18 lp it leaves the arena, and the vertical drag, the last member, waits for its answer until the vertical travel passes 18 lp: a row that keeps its grab by then gets the touch (also a move or two late, as under Qt Quick's touch compression), one that refuses loses it to the vertical drag, or is canceled at the release. Flutter's row would win at its slop at once; the wait stands for the moves its recognizer sees before Qt Quick delivers them to the row. A tie goes to the vertical drag. Tests: `sideways*`, `sidewaysContract` (also run with touch compression on, `swiperow-compressed`) and `unmarkedSlowSwipeWithDrift_listTakesTouch` in tests/auto/swiperowtest.cpp; [decision 0043](decisions/0043-sideways-drag-rows-compete.md).
- **A diagonal swipe on such a control.** If one move passes the vertical slop and, with its horizontal part, the control's own threshold, the list wins here: its vertical rule decides before the move is delivered. In Flutter the control's horizontal recognizer lies deeper, handles the move first and wins.
- **Stacking.** The scroller checks only that the press lies inside the marked item, not whether another item above it under the finger takes the press. The other way round, the marker need not take the press itself: any Item works, also a plain one that accepts no input, as a child or a sibling filling the handle; Qt Quick's delivery decides who gets the press.

### 7.2 New dimensions, and Qt's own moves of the content

A ListView whose rows differ in height estimates the size of the rows it has not created, so `originY` and `contentHeight` change all through a fling. Flutter tells the activity about new extents:

```
// widgets/scroll_position.dart:613-622, 644-662   applyViewportDimension, applyContentDimensions:
//   only if min or max moved by more than Tolerance.defaultTolerance.distance (1e-3),
//   or the viewport changed, then applyNewDimensions() -> activity.applyNewDimensions()
// widgets/scroll_activity.dart:135       ScrollActivity: nothing (drag, hold)
// widgets/scroll_activity.dart:186-188   IdleScrollActivity: goBallistic(0.0)
// widgets/scroll_activity.dart:615-617   BallisticScrollActivity: goBallistic(velocity)
```

The port follows `originY`, `contentHeight`, the margins and the height the same way: a fling or a spring is rebuilt from the position the scroller wrote last (not from `contentY` read back, which Qt may have rounded) with the simulation's velocity at its last frame, and its time base is that frame's time, as a Ticker started inside a frame takes the frame's time stamp. iOS's friction has no memory, so a rebuilt fling goes on along the same curve; a spring aims at the new bound. A content that is idle and out of range springs back. The physics comparison does not change.

Qt also moves the content by itself, which Flutter's ScrollPosition never does (Qt 6.11.3):

```
// qquickflickable.cpp:857-858     setContentY ends any movement: the Flickable never counts as moving
// qquickflickable.cpp:2662-2664   setContentHeight, not moving: fixupY in the Immediate mode
// qquicklistview.cpp:1672         ListView: Immediate for every move not made by a mouse
// qquickitemview.cpp:1293-1304    a header's geometry change: fixup
// qquickitemview.cpp:2098-2100    the layout pass: fixupPosition(), before updateViewport() (2106)
//                                 sets the new contentHeight
// qquickflickable.cpp:448-454     adjustContentPos: Immediate sets the position through the timeline
// qquickflickable.cpp:502-529     fixup: an overscrolled content goes exactly onto its bound,
//                                 one in range onto a whole pixel
```

Without a guard a frame shows the content at the bound and the next frame the overshoot again, and a spring that aimed at an old bound stops short and starts again. So while the scroller drags, holds or flings, a change of `contentY` that it did not write is judged:

| The change | Taken as | The scroller |
|---|---|---|
| lands exactly on the bound its own position is past (the top for an overscroll at the top, the bottom at the bottom) | Qt's fixup | writes its position back at once, inside the change's notification. Each fixup gets exactly one write-back, and a write-back causes at most one more: it carries the motion's direction (section 7.3), so the building ahead that the list put off runs inside it, changes the estimated `contentHeight`, and Qt rounds again. Under Clamping, which has no overscroll, the bound stays. |
| moves a position in range by less than 1 lp onto a whole pixel | Qt's rounding | writes its position back at once, as for the fixup, also under Clamping (the position is in range). Flutter never rounds the position, and the frame being built would show the rounded one: in a list of rows of different heights the estimated `contentHeight` changes whenever a row is built, so a fling or a drag would show a frame off by up to 1 lp every few frames. A write-back sets a position in range that is not whole, which Qt's fixup leaves as it is. While the scroller is idle, Qt's rounding stands. |
| anything else | not judged yet (pending) | judges it by the same two rows, against the dimensions of that moment, at the first of the points below; what is still neither is the application's move: `ScrollPositionWithSingleContext.jumpTo` (scroll_position_with_single_context.dart:197-207), the activity ends at that position (goIdle), then goBallistic(0.0), which springs back only if it is out of range |

Why a pending state: in the layout pass the item view re-estimates `originY` before it sets the new `contentHeight`, so the bottom bound the scroller reads there (`originY + contentHeight - viewport`) is off, by hundreds of lp in a long list of rows of different heights. Qt's fixup onto its own new bottom bound, or its rounding of a fling that Qt sees in range, would be taken for the application's move, and a fling into the bottom would stop dead at the bound. A pending change is judged at the first of:

1. a change of the dimensions (`onDimensionsChanged`, before the activity hears of them): the same layout pass sets the new `contentHeight` right after its fixup (qquickitemview.cpp:2100, 2106), so a fixup is written back before anything is drawn;
2. the scroller's next own step, before it writes: a frame, a drag's move (finger or trackpad), a new touch, the end of a drag, a wheel step, a change of the top margin or of the physics;
3. a queued call, for a hold or a drag without moves, which have no step.

Nothing the scroller writes overtakes a pending change, so the application's move is never written over before it is judged. A second foreign change while one is pending replaces it: nothing was written in between and each change sets the whole position, so the last value is the one to judge. A pending change found when the scroller is idle again is dropped; every path that ends an activity judges it first.

Whether the dimensions changed does not tell the fixup from the application's move: in the layout pass the fixup runs before the new `contentHeight` is set, and `originY` need not move (a row in view that grows). No public API tells them apart either: `positionViewAtIndex()` and a `contentY` write go through `setContentY`, and both emit only `contentYChanged`. That leaves one gap: while the content is overscrolled, a move of the application onto that same bound (`positionViewAtBeginning()` during an overscroll at the top) keeps the scroller's spring, which ends at the same place about 0.3 to 0.5 s later instead of jumping there; during a finger's drag past the bound such a move waits for the lift. A move anywhere else wins and ends the activity, at the latest at the scroller's next step. tests/auto/topedgetest.cpp pins all of this at both edges, with the list's layout pass run after every frame.

### 7.3 The Flickable's velocity

A write of `contentY` or `contentX` tells Qt no velocity, and a `ListView` or `GridView` takes the side on which it builds rows ahead of the view (its `cacheBuffer`) from the sign of that velocity (`QQuickListView::viewportMoved`, `QQuickGridView::viewportMoved` in Qt 6.11). Without one it builds only below the content, so while a scroller moved a list up every row that came in at the top was built in the frame that showed it. So right before each of its writes `PlatformScroller` tells its target the velocity of its move, and `PageScroller` its pages': a fling's or a spring's velocity, and for a drag or a tap's move only its direction (1 lp/s; the scroller tracks no speed of a drag). A held list and a list at rest have 0. The Flickable reports it as `verticalVelocity` or `horizontalVelocity` (positive while `contentY` or `contentX` grows) and emits `verticalVelocityChanged` and `horizontalVelocityChanged` together on every change (Qt emits both); it tells no movement, flick or drag (`moving`, `flicking` and `dragging` stay false). Qt's own rounding of the content resets the velocity to 0 in between (its fixup ends with `movementEnding`), which is why it is told before every write. This uses Qt's private `QQuickFlickablePrivate` (flickablevelocity.cpp). A list at rest has built rows ahead below the view only, so the first frame of a move up from rest may still build the row that comes in at the top. tests/auto/topedgetest.cpp (`buildsAheadOfTheMove`, `velocityFollowsTheScroller`, `listSignalsNoMovement`) and tests/auto/pagescrollertest.cpp (`buildsAheadOfTheMove`) pin it.

## 8. Reference script

`python3 tools/flutter_ref.py <cmd>`, CSV on stdout, summary and decision on stderr:

| Command | Purpose |
|---|---|
| `overdrag --viewport 932 --drag 0:300 [--finger-speed 600 --event-hz 120 --slop --no-threshold --rate fast]` | finger travel → pixels (waypoints `a:b:c` possible, e.g. there and back) |
| `fling --pixels 0 --min 0 --max 5000 --viewport 932 --velocity 3000 [--dt-ms 1 --dpr 3 --carried V --raw --rate fast]` | ballistic until isDone, column `phase` = friction/spring |
| `release --pixels -120 --min 0 --max 5000 --viewport 932` | spring back without velocity |
| `route --forward` / `route --reverse` | controller, top/bottom (fraction of width), shadow and barrier alpha |
| `backswipe --width 430 --release-x 200 --velocity 500 [--fling-offset X --raw]` | decision (stderr) and trajectory (px) |
| `velocity --samples 0:0,8:10,16:22` | iOS, LSQ and macOS tracker from (t_ms:pos) samples |
| `selftest` | sanity checks |

**Cross-check against real Flutter.** The `flutter test` run took place on 2026-10-26 in a scratch project with SDK 3.41.7. It used the real classes BouncingScrollPhysics/-Simulation, ScrollDragController and Curves, both trackers, and widget tests for CupertinoPageRoute push/pop and back swipe (fast and slow) at 430×932 lp and dpr 3. Fling (middle, bottom edge, top edge with −8000), release (top, bottom with v), overdrag, route forward/reverse and back swipe match in row count and isDone time. Values deviate by at most 5e-7 (rounding), curves by 0.0. The only exception is the first push frame in the widget test, because the new page is offstage there (see 6.1).

## 9. Not sourced or not covered

- **Whether iOS devices report their own `physicalTouchSlop`:** In the SDK's engine sources (`engine/src/flutter/shell/platform`), only Android and Fuchsia set this value. On iOS, kTouchSlop = 18 therefore applies. Not verified on a device.
- **Event rate and timestamps of real iOS touches** (60/120 Hz, coalescing) are engine runtime behavior and cannot be established from framework sources.
- **Comparison with native UIKit:** The goal was to replicate Flutter. Differences between Flutter and UIKit were not investigated.
- **Not covered:** scrollbar (CupertinoScrollbar), large-title navigation bar, hero flights, `CupertinoPageRoute` with `fullscreenDialog`, rubber-banding with nested scrollables, the predictive back API (`handleStartBackGesture`) on iOS (section 17 covers it for Android), and keyboard scrolling (trackpad scrolling: section 18).

---

## 10. Android scrolling: which classes apply

Sections 10 to 16 are the template for `PlatformScroller` with `physics: Clamping`: the default behavior of a vertical `Scrollable` on `TargetPlatform.android` in a `MaterialApp` with Material 3, without customization. Version, source, units and sign conventions are those of the top of this document; paths are again relative to `packages/flutter/lib/src/`.

```
// material/app.dart:1153             MaterialApp: scrollBehavior ?? const MaterialScrollBehavior()
// material/app.dart:845              getPlatform = Theme.of(context).platform
// widgets/scroll_configuration.dart:234-236, 243-256   (MaterialScrollBehavior does not override it)
physics         = ClampingScrollPhysics(parent: RangeMaintainingScrollPhysics())
// widgets/scroll_configuration.dart:213-224
velocityTracker = VelocityTracker.withKind(kind)          // the plain least-squares tracker
// material/app.dart:869-901          useMaterial3 ? stretch : glow (:873-875), stretch on android only (:882-889)
indicator       = StretchingOverscrollIndicator(axisDirection, clipBehavior: Clip.hardEdge)
// widgets/scroll_configuration.dart:126-138
multitouch      = MultitouchDragStrategy.latestPointer
// material/app.dart:848-867          no scrollbar on android
```
- `ThemeData.useMaterial3` defaults to true (material/theme_data.dart:413), so the stretch is the default. With Material 2, or without a `MaterialApp` (the base `ScrollBehavior`, scroll_configuration.dart:178-195), Android gets the `GlowingOverscrollIndicator` instead. The glow is not part of this reference.
- A vertical `ScrollView` without a controller of its own and with `primary` unset wraps the physics in `AlwaysScrollableScrollPhysics` (widgets/scroll_view.dart:135-142). The widget test showed the chain `AlwaysScrollableScrollPhysics -> ClampingScrollPhysics -> RangeMaintainingScrollPhysics`. Without that wrapper, content shorter than the viewport takes no drag at all (`shouldAcceptUserOffset`, scroll_physics.dart:218-227); with it, such content stretches in both directions. The reference and the port assume the wrapper, as the iOS part does ("short content still bounces"). `PlatformScroller.alwaysScrollable: false` is the port without it, for both behaviors (`setCanDrag`, widgets/scrollable.dart:776-842).

## 11. Constants (Android)

| Name | Value | Source |
|---|---|---|
| Clamping.minFlingVelocity | kMinFlingVelocity = **50 lp/s** (iOS: 100) | widgets/scroll_physics.dart:469 |
| Clamping.maxFlingVelocity | kMaxFlingVelocity = 8000 lp/s | scroll_physics.dart:472 |
| Clamping.minFlingDistance | kTouchSlop = 18 lp | scroll_physics.dart:457 |
| Clamping.dragStartDistanceMotionThreshold | **null**: no start threshold (iOS: 3.5 lp) | scroll_physics.dart:488 |
| Clamping.carriedMomentum | **0**: no momentum from the fling before (iOS: up to 40000) | scroll_physics.dart:480-482 |
| Clamping.applyPhysicsToUserOffset | identity: no friction | scroll_physics.dart:204-206 |
| Spring (only when out of range) | the default spring of section 2 | scroll_physics.dart:411-418 |
| Tolerance | as in section 2 (dpr 3: 6.667 lp/s, 0.333 lp) | scroll_physics.dart:439-445 |
| ClampingScrollSimulation.friction | **0.015** | widgets/scroll_simulation.dart:169 |
| _kDecelerationRate | ln 0.78 / ln 0.9 = **2.358201815** | scroll_simulation.dart:201 |
| _kInflexion | 0.35 | scroll_simulation.dart:204 |
| _physicalCoeff | 9.80665 · 39.37 · 160.0 · 0.84 = 51890.2017 lp/s² | scroll_simulation.dart:208-215 |
| referenceVelocity | friction · _physicalCoeff / _kInflexion = 2223.866 lp/s | scroll_simulation.dart:221 |
| Tracker: history, horizon, min. samples | 20 samples, 100 ms, 3 | gestures/velocity_tracker.dart:143-145 |
| Tracker: _assumePointerMoveStoppedMilliseconds | 40 ms | velocity_tracker.dart:142 |
| Stretch: _stretchIntensity | **0.016** | widgets/overscroll_indicator.dart:870 |
| Stretch: _exponentialScalar | e / 0.33 = 8.237218 | overscroll_indicator.dart:869 |
| Stretch: minOverscroll, maxOverscroll | −1.0, 1.0 | overscroll_indicator.dart:872-873 |
| Stretch: _flingVelocityFriction, _maxFlingVelocity | 1/6000, 0.5 | overscroll_indicator.dart:877, 885 |
| Stretch: _absorbImpactVelocityFriction, _maxAbsorbImpactVelocity | 1/3000, 1.25 | overscroll_indicator.dart:881, 889 |
| Stretch: kNaturalFrequency, kDampingRatio | 24.657, 0.98 (Android's EdgeEffect.java) | overscroll_indicator.dart:895-896 |
| Stretch: kTimeCorrectionFactor | 0.8 ("eyeballed" against the platform) | overscroll_indicator.dart:914 |
| Stretch spring | mass 1, stiffness 24.657²·0.8² = 389.0993, ratio 0.98 → damping 38.6622 (underdamped) | overscroll_indicator.dart:920, 928-932 |
| Stretch simulation tolerance | the default 1e-3 (stretch and stretch/s) | physics/tolerance.dart:20 |
| Shader: maxStretchIntensity, interpolationStrength | 1.0, 0.7 | widgets/stretch_effect.dart:155, 158 |
| precisionErrorTolerance | 1e-10 | foundation/constants.dart:71 |

**Other versions.** Only 3.41.7 was read. Nothing here was compared with an older or newer Flutter; read the stretch (its spring, the velocities going into it, the shader of section 15.3) and `ClampingScrollSimulation` again before assuming any of this for another version.

## 12. Dragging and the edges

### 12.1 Drag start
The recognizer and the arena are those of section 3.1. Two things differ in `ScrollPositionWithSingleContext.drag` (widgets/scroll_position_with_single_context.dart:264-276):
```
carriedVelocity              = physics.carriedMomentum(heldPreviousVelocity) = 0     // no momentum
motionStartDistanceThreshold = physics.dragStartDistanceMotionThreshold     = null  // scroll_activity.dart:274
   => _offsetSinceLastStop stays null: every delta passes _adjustForScrollStartThreshold unchanged (:350-394)
```
So the first move event already moves the content 1:1, and a fling that is touched and swiped again gets nothing added.

### 12.2 A move: applyUserOffset, setPixels, applyBoundaryConditions
```
// scroll_position_with_single_context.dart:129-132, scroll_physics.dart:204-206
applyUserOffset(delta): setPixels(pixels - delta)

// widgets/scroll_position.dart:366-400
setPixels(newPixels):
  if newPixels == pixels: return 0
  overscroll = physics.applyBoundaryConditions(position, newPixels)
  old = pixels; pixels = newPixels - overscroll
  if pixels != old:  ScrollUpdateNotification            // first
  if |overscroll| > 1e-10:  OverscrollNotification(overscroll); return overscroll   // then
  return 0

// scroll_physics.dart:847-889   ClampingScrollPhysics.applyBoundaryConditions(position, value)
if value < pixels && pixels <= min:  return value - pixels    // at or past the top, moving out: nothing moves
if max <= pixels && pixels < value:  return value - pixels    // at or past the bottom, moving out
if value < min && min < pixels:      return value - min       // crossing the top edge: stop on it
if pixels < max && max < value:      return value - max       // crossing the bottom edge
return 0
```
**Details**
- `pixels` never leaves the range through a drag or a fling. A move that crosses an edge puts the position exactly on it; the rest of the delta is the overscroll, which only the indicator sees.
- A drag carries its `DragUpdateDetails` in the `OverscrollNotification` and velocity 0 (scroll_activity.dart:511-524); a fling carries its velocity and no details (:646-657). The indicator tells the two apart by that.
- Moving back from an edge is not held back: the first delta toward the content moves it 1:1, whatever the stretch still shows.
- Content shorter than the viewport (`min == max`): the first two rules both apply, so every delta is overscroll, in either direction, and `pixels` never changes.
- A position that already is out of range (only after the extents changed) may move back in but not further out.

## 13. Release: fling velocity and the ballistic activity

### 13.1 The plain VelocityTracker (gestures/velocity_tracker.dart:138-256)
```
addPosition(t, pos): ring buffer of 20 samples; reset stopwatch                          // :163-171
getVelocityEstimate():
  if stopwatch since last sample > 40 ms: velocity 0 AND offset 0                        // :181-188
  from the newest sample backwards, while age <= 100 ms and gap to the next newer <= 40 ms:   // :207-230
     collect (time = -age in ms, position), weight 1
  offset = newest.pos - oldest collected.pos
  if >= 3 samples: quadratic least squares fit (gestures/lsq_solver.dart:106-201);
                   velocity = linear coefficient · 1000                                  // :232-246
  else velocity = 0 (offset stays)                                                       // :250-255
```
Samples are the local positions of PointerDown and PointerMove (gestures/monodrag.dart:654-667), their times `Duration`s, i.e. whole microseconds.

### 13.2 Recognizer rules (gestures/monodrag.dart:942-962, widgets/scrollable.dart:799-801)
```
isFling = |v| > minFlingVelocity (50) && |offset| > minFlingDistance (18)
if !isFling: velocity = 0
else:        velocity = clamp(v, -8000, +8000)
```
`offset` is the distance over the samples of the fit only, so at most over the last 100 ms. A swipe needs more than 18 lp within that window to become a fling, however far it went before.

### 13.3 ScrollDragController.end and createBallisticSimulation
```
// scroll_activity.dart:419-442
velocity = -primaryVelocity                 // no carried momentum (retainMomentum is false)
goBallistic(velocity)

// scroll_physics.dart:892-925   ClampingScrollPhysics.createBallisticSimulation(position, velocity)
if outOfRange:
   end = pixels > max ? max : min
   return ScrollSpringSimulation(spring, pixels, end, min(0.0, velocity), tolerance)
if |velocity| < tolerance.velocity: return null
if velocity > 0 && pixels >= max:   return null
if velocity < 0 && pixels <= min:   return null
return ClampingScrollSimulation(position: pixels, velocity: velocity, tolerance: tolerance)

// scroll_position_with_single_context.dart:149-157
goBallistic: simulation != null ? BallisticScrollActivity : goIdle()
```
**Details**
- A release at an edge with a velocity toward it starts nothing: the position goes idle, and the `ScrollEndNotification` of the drag hands the finger's velocity to the stretch (section 15.1).
- The spring branch is only reached after the extents changed while the position was out of range. `math.min(0.0, velocity)` drops a positive velocity at either edge (:907): at the top that is the velocity back toward the content, at the bottom the one away from it.

### 13.4 The ballistic activity at an edge (widgets/scroll_activity.dart:584-666)
```
per frame: t = frame time - time of first frame
           overscroll = setPixels(sim.x(t))                 // :619-635
           if |overscroll| >= 1e-10: goIdle()               // the fling ends on the edge, in this frame
           (else) if sim.isDone(t): goBallistic(0.0)        // in range: idle
OverscrollNotification.velocity = AnimationController.velocity = sim.dx(t)    // :646-657
           // 0 if the simulation is done in that same frame (animation/animation_controller.dart:401-408, 947-953)
```
The fling does not slow down toward the edge and does not bounce: it stops on the edge in the first frame whose `x(t)` lies beyond it, and its velocity at that moment goes into the stretch.

## 14. ClampingScrollSimulation (widgets/scroll_simulation.dart:164-266)

```
rate = ln 0.78 / ln 0.9                                                       // :201
referenceVelocity = friction · _physicalCoeff / _kInflexion                   // :221
androidDuration   = (|v| / referenceVelocity)^(1 / (rate - 1))                // :224-225  (s)
duration = rate · _kInflexion · androidDuration                               // :229
distance = v · duration / rate                                                // :235  (signed)
x(t)  = position + distance · (1 - (1 - clamp(t/duration, 0, 1))^rate)        // :251-254
dx(t) = v · (1 - clamp(t/duration, 0, 1))^(rate - 1)                          // :257-260
isDone(t) = t >= duration                                                     // :263-265
```
Source lines:
```dart
// scroll_simulation.dart:251-260
double x(double time) {
  final double t = clampDouble(time / _duration, 0.0, 1.0);
  return position + _distance * (1.0 - math.pow(1.0 - t, _kDecelerationRate));
}
double dx(double time) {
  final double t = clampDouble(time / _duration, 0.0, 1.0);
  return velocity * math.pow(1.0 - t, _kDecelerationRate - 1.0);
}
```
**Details**
- It travels the distance of Android's `OverScroller` (`getSplineFlingDistance`) in a shorter time (`rate · 0.35 ≈ 0.825` of Android's duration) and without the spline, so that the deceleration depends on the velocity only (:139-146). It is not Android's curve.
- Examples: 300 lp/s → 24.02 lp in 188.8 ms; 3000 lp/s → 1308.92 lp in 1028.9 ms; 8000 lp/s → 7186.36 lp in 2118.4 ms.
- The tolerance is not used: the simulation ends by time, exactly at `position + distance` with velocity 0, in the first frame with `t >= duration`. There is no early stop as with the iOS friction simulation, and the dpr only decides whether a fling starts at all (`|v| >= tolerance.velocity`).

## 15. Stretch overscroll (widgets/overscroll_indicator.dart:662-1038)

The indicator wraps the scrollable, listens to its scroll notifications and keeps one number, `overscroll` in −1..1 (the stretch): negative when the content is pulled at the top (leading) edge, positive at the bottom. `_StretchController` owns it.

### 15.1 Notifications (overscroll_indicator.dart:718-780)
```
OverscrollNotification(overscroll, velocity, dragDetails):
  _totalOverscroll += overscroll                                    // lp, signed
  if velocity != 0:          controller.absorbImpact(velocity)      // a fling hit the edge
  elif dragDetails != null:  controller.pull(clamp(_totalOverscroll / viewportDimension, -1, 1))
ScrollUpdateNotification:    _totalOverscroll = 0; controller.scrollEnd(0.0)     // the position moved
ScrollEndNotification:       _totalOverscroll = 0
                             controller.scrollEnd(dragDetails?.velocity.dy ?? 0.0)   // finger velocity
```
A `ScrollEndNotification` is sent when a scrolling activity (drag, ballistic) is replaced by one that is not (idle, hold) (widgets/scroll_position.dart:1011-1036). It is sent by the old activity, and only a drag's carries details, with the finger velocity after the recognizer's rules of section 13.2 (scroll_activity.dart:526-535). A drag that goes on into a fling sends none.

### 15.2 _StretchController (overscroll_indicator.dart:837-1038)
```
pull(d):                                           // d = total overscroll / viewport, -1..1      :1012-1029
  if an animation runs: _interruptedOverscroll = its current value; stop it
  overscroll = clamp(sign(d) · 0.016 · (|d| + 1 - e^(-|d| · e/0.33)) + _interruptedOverscroll, -1, 1)

absorbImpact(v):                                   // v = the fling's velocity, lp/s               :957-968
  if v == 0: return
  animate(spring from overscroll to 0 with velocity clamp(v / 3000, -1.25, 1.25) · 0.8)

scrollEnd(v):                                      // v = finger velocity, lp/s                    :971-984
  if v == 0 && overscroll == 0: return
  if no animation runs:
     animate(spring from overscroll to 0 with velocity clamp(-v / 6000, -0.5, 0.5) · 0.8)

animate(sim):                                      // AnimationController.unbounded, own Ticker    :991-1006
  per frame: overscroll = clamp(sim.x(t), -1, 1);  t = frame time - time of first frame
  when sim.isDone(t): overscroll = 0; _interruptedOverscroll = 0
sim = SpringSimulation(mass 1, stiffness 389.0993, damping 38.6622; start, end 0, velocity)   // :928-952
      x(t) as in section 5.2 (underdamped), isDone: |x| < 1e-3 && |dx| < 1e-3
```
Source lines:
```dart
// overscroll_indicator.dart:1019-1028
final pullDistance = normalizedOverscroll;
final double absDistance = pullDistance.abs();
final double linearIntensity = _stretchIntensity * absDistance;
final double exponentialIntensity =
    _stretchIntensity * (1 - math.exp(-absDistance * _exponentialScalar));
final double directionSign = pullDistance.sign;
final double newOverscroll = directionSign * (linearIntensity + exponentialIntensity);
overscroll = newOverscroll + _interruptedOverscroll;
```
**Details**
- The pull is a function of the total overscroll of the drag, not incremental: 200 lp of 932 give 0.016702, a whole viewport 0.031996, which is the most a drag can reach (3.2 %). It is computed from the finger's travel past the edge, so it does not depend on the event rate.
- After a pull the stretch stays as it is until something starts an animation: the lift (`scrollEnd` with the finger's velocity) or a move back into the content (`scrollEnd(0)` through the update notification). The content itself moves back 1:1 at once; the stretch follows by its spring. A release from 0.016702 at rest is back at 0 after 384 ms.
- The velocity of a lift in motion stretches further first: lifted at 3000 lp/s with the finger still moving in the direction of the pull, 0.016702 grows to 0.021418 after 28 ms.
- A fling into an edge: 3000 lp/s give a peak of 0.015121 51 ms after the impact, at rest after 430 ms. From 3750 lp/s on the velocity is capped (1.25), peak 0.018902.
- The animation's time base is that of a Ticker: `t = 0` at its first frame. One started inside a frame (the impact happens in the fling's tick) takes that frame's time stamp and ticks for the first time in the next frame (scheduler/ticker.dart:202-205). One started by a pointer event has `t = 0` at the next frame.
- `scrollEnd` does nothing while an animation runs. `absorbImpact` replaces a running one, starting from the current value.
- **Quirk:** `_interruptedOverscroll` is only reset when an animation runs to its end (:998-999), not when a new pull starts. A pull that interrupts a recede therefore adds the interrupted value to every later pull of that gesture, and to those of later gestures until an animation completes. The reference and the port keep that.
- **Quirk:** the confirmation notification (`OverscrollIndicatorNotification`) is dispatched for every overscroll notification, because the check `_lastNotification.runtimeType is! OverscrollNotification` (:729) is always true. Nothing in a default app disallows the indicator, so this has no effect here.
- The spring is underdamped but almost critical (ratio 0.98): released at rest, it swings past zero by about 2e-7 of the start value, far below the simulation's tolerance. The stretch does not visibly oscillate.

### 15.3 How the stretch is drawn (widgets/stretch_effect.dart, material/shaders/stretch_effect.frag)
```
// overscroll_indicator.dart:795-830
stretchStrength = -overscroll                      // axis direction down; > 0: pulled at the top
child = StretchEffect(stretchStrength, axis, child: the scrollable)
ClipRect only if stretch != 0 and viewportDimension != the screen's main axis size (then Clip.hardEdge)
```
`StretchEffect.build` has two paths (stretch_effect.dart:89-111):

**With shader filters** (`ui.ImageFilter.isShaderFilterSupported`, which is true exactly when Impeller is on: engine `lib/ui/painting.dart:4412`; Impeller is the default on Android, engine `common/settings.h:222-228`): the scrollable is drawn into a layer and filtered with the fragment shader `shaders/stretch_effect.frag`, itself a port of Android's `StretchEffect.cpp`. With `o = stretchStrength`, `u_max_stretch_intensity = 1` and `u_interpolation_strength = 0.7`, the output pixel at the normalized position `p` (0 = top of the viewport, 1 = bottom) shows the source at
```
o > 0:  src(p) = 1/(1+o) - (1-p) / (1 + o·(0.3 + 0.7·(1-p)))           // stretch_effect.frag:30-46, 122
o < 0:  src(p) = 1 - (1/(1+|o|) - p / (1 + |o|·(0.3 + 0.7·p)))          // :48-66
```
The edge the content is pulled from stays (`src(0) = 0` for `o > 0`), the other edge shows the source at `1/(1+|o|)` from it, and in between the stretch is uneven: strongest at the pulled edge (magnified by `(1+|o|)²/(1+0.3·|o|)`, about `1+1.7·|o|`), weakest at the far edge (`1+0.3·|o|`). Hit tests are not transformed.

**Without shader filters** (Skia; also `flutter test`): a `Transform` with `Matrix4.diagonal3Values(1, 1 + |stretchStrength|, 1)`, aligned to the top center for `stretchStrength > 0` and to the bottom center otherwise, `FilterQuality.medium` while stretched (stretch_effect.dart:94-110). A uniform scale of the whole scrollable around the pulled edge. Flutter's documentation calls it an approximation of the shader (:16-17).

Both paths agree at the two edges of the viewport. In between, the uniform scale shows content up to 1.6 lp (stretch 0.01), 3.2 lp (0.02) or 5.0 lp (0.032) further along than the shader does, at the middle of a 932 lp viewport.

**Pitfall of the Transform path:** a `Transform` also transforms hit tests, and a pointer keeps the transform of its down event. A finger that goes down while the content is stretched by `s` therefore has all its deltas and tracker positions divided by `1 + |s|` for that gesture (gestures/monodrag.dart:664, 677-679). The widget test showed exactly this (6 lp moves arrive as 5.9456 lp at a stretch of 0.00914). The shader path does not transform hit tests. The reference and the port follow the shader path here: deltas are not scaled.

## 16. Android scrolling: porting, reference script, cross-check

### 16.1 Porting to Qt
Pitfalls 1, 3, 5, 10 and 11 of section 7 apply unchanged (of 11 only the hold: its velocity is not used). Pitfall 2 matters for the tracker only, since a drag moves 1:1. Pitfalls 4, 6, 7, 8 and 9 are iOS only. In addition:

1. The edge is exact. Clamp with the four rules of 12.2, not with `qBound`: they also say how much of a move was overscroll, which is what drives the stretch, and they treat short content and a position out of range as Flutter does.
2. Send the stretch its events in Flutter's order: for a move, first "the position changed" (if it did), then "overscroll"; a "scroll end" when a drag or a fling is followed by idle or hold, with the finger's velocity only after a drag.
3. A fling ends in the frame it reaches the edge. Hand `sim.dx(t)` of that frame to the stretch, 0 if the simulation is done in it.
4. The stretch animates on its own clock subscription, independent of the scroll activity: it goes on while the position is idle, held or dragged again. When both run in a frame, the stretch ticks first (its Ticker is the older one in every case that can occur).
5. Tracker: the fit's times are whole microseconds from each sample's own time stamp (round every time stamp, then subtract). `lsq_velocity_estimate` in `tools/flutter_ref.py` rounds the differences instead; feed it time stamps that are already whole microseconds. At 120 Hz (8333.33 µs) the two differ by 1e-5 of the velocity.
6. Draw the stretch on the viewport's own coordinates: the fixed edge is the top or bottom of the viewport, not of the content. In Qt Quick the transform sits on the Flickable's content item, so its origin has to follow `contentY`.

### 16.2 What the port does differently, on purpose
- **Drawing:** the port draws the stretch as the Transform path does (a scale of the content item along the scroll axis). The shader path, which is what an Android device shows, is not ported: it needs the list rendered into a texture and a shader of this module's own. The amount and its timing are the same for both.
- **Pointer deltas while stretched** are not scaled (the shader path's behavior, see 15.3).
- **Clip:** Flutter clips the stretched scrollable to its box when it does not fill the screen. The port leaves that to the target's own `clip`.
- **Touch slop:** on an Android device the slop that decides the arena is the system's, `ViewConfiguration.getScaledTouchSlop()` divided by the dpr (engine `FlutterView.java:1579`; gestures/gesture_settings.dart:30-32, gestures/events.dart:2552-2561), commonly 8 lp instead of 18. The port keeps 18 for both behaviors; the arena is shared and unchanged. `minFlingDistance` is 18 in Flutter too.
- **RangeMaintainingScrollPhysics** (scroll_physics.dart:567-651) is not ported, as for iOS: when the content shrinks under an idle position, Flutter corrects the position at once, the port lets the spring of 13.3 bring it back.

### 16.3 Reference script
| Command | Purpose |
|---|---|
| `clamping-fling --pixels 4900 --min 0 --max 5000 --viewport 932 --velocity 3000 [--dt-ms 1 --dpr 3 --raw]` | fling per frame until the position and the stretch rest: `pixels`, `velocity`, `phase` (ballistic/stretch/idle), `stretch` |
| `clamping-drag --pixels 0 --drag 0:300 [--finger-speed 600 --event-hz 120 --slop --lift-delay-ms 0 --dt-ms]` | drag (waypoints `a:b:c`), lift, then frames until rest: `pixels` and `stretch`; one frame follows each event |
| `stretch --pull -200 --viewport 932 [--release-velocity 0]` or `stretch --impact 3000` | the stretch over time after a pull is released or a fling hit the edge, with the scale of the Transform path |

In Python, `ClampingScrollable` is the model of the whole (position, physics, indicator) with `hold`, `drag_start`, `drag_update`, `drag_end`, `go_ballistic` and `frame`; `tools/compare_physics.py` replays the test host's runs with it.

**Cross-check against real Flutter.** `flutter test` on 2026-12-01 in a scratch project outside the repo with SDK 3.41.7, 430×932 lp at dpr 3:
- Unit level: `ClampingScrollSimulation` (six velocities, every ms until done), `ClampingScrollPhysics.applyBoundaryConditions` (162 cases incl. short content and positions out of range), `createBallisticSimulation` (40 cases, type and values), the physics' constants, `VelocityTracker` (seven sample sets). Deviation 0.0 for the simulations and the boundary rules, 2.7e-11 lp/s for the tracker.
- Widget level: a default `MaterialApp` with a `ListView` (which confirmed the classes of section 10: `MaterialScrollBehavior`, the physics chain, `VelocityTracker`, one `StretchingOverscrollIndicator`, no glow). 22 runs: flings from goBallistic at 300 to 20000 lp/s in range, into both edges, at an edge; drags into both edges with and without a tap competitor; out, back in, out again, rest, lift; a drag across an edge; swipes with uneven sample spacing with and without the 40 ms rule; a swipe whose fling hits the edge; a touch during a fling and a pull during the recede; short content. Per frame `position.pixels` and `StretchEffect.stretchStrength` were compared with `ClampingScrollable`: all runs have the same frame count until rest, positions deviate by at most 1.4e-10 lp, the stretch by at most 6.4e-17.
- `flutter test` has no Impeller, so it ran the Transform path. For the one run with a touch during a stretch, the replay had to divide the finger's deltas by the scale at touch down (15.3); without that the stretch deviates by 6.3e-5 (0.06 lp of a 932 lp viewport). The shader path was read, not run.

### 16.4 Not sourced or not covered
- **What an Android device shows** was not measured: neither the shader's picture nor native Android's own stretch and fling. The goal was to replicate Flutter; `ClampingScrollSimulation` deliberately differs from Android's curve (section 14), and Flutter's stretch timing is its own estimate (`kTimeCorrectionFactor`).
- **Event rate and time stamps of real Android touches** (and Flutter's optional resampling) are engine runtime behavior.
- **Not covered:** `GlowingOverscrollIndicator` (Material 2), the shader drawing, horizontal scrolling and reversed axes, `OverscrollIndicatorNotification.disallowIndicator`, nested scrollables, multitouch (`latestPointer`), `ScrollBehavior.dragDevices`, trackpad and mouse wheel (`pointerScroll`), `animateTo`/`jumpTo`, scrollbars, and Android's haptics.

---

## 17. Page transition on Android: MaterialPageRoute

Default behavior of `MaterialPageRoute` on `TargetPlatform.android` in the same Flutter version, without customization. Ported in `flutterroute.*`, `pagenavigator.*` (`PageNavigator.FadeTransition`) and `RouteFrame.qml`. Section 9 lists the predictive back API as not covered; that holds for `CupertinoPageRoute`, this section covers it for `MaterialPageRoute`.

### 17.1 Which classes apply
```
// material/page_transitions_theme.dart:806-813
TargetPlatform.android: PredictiveBackPageTransitionsBuilder()
// material/predictive_back_page_transitions_builder.dart:50-51, 61-94
transitionDuration = FadeForwardsPageTransitionsBuilder.kTransitionMilliseconds        // 450 ms
buildTransitions:  _PredictiveBackGestureDetector(builder:
    route.popGestureInProgress ? _PredictiveBackSharedElementPageTransition(...)       // a back gesture runs
                               : FadeForwardsPageTransitionsBuilder().buildTransitions(...))   // push, pop, back button
```
- `popGestureInProgress` is `navigator.userGestureInProgress` (widgets/routes.dart:1905). It is true for **every** route of the navigator while a gesture runs, so the page below is drawn by the predictive back transition too, which does not use its `secondaryAnimation` (the TODO at predictive_back_...dart:470-472): it stays in place, unchanged.
- The route's transitions are rebuilt whenever its animation or secondary animation changes (routes.dart:1105, 1207-1209), so the switch between the two happens with the gesture's first and last change of a value.
- Two `MaterialPageRoute`s have the same `delegatedTransition` (material/page.dart:142-159), so `receivedTransition` stays null (routes.dart:2196-2204) and each route draws its own secondary transition.
- `MaterialPageRoute.barrierColor` is null (page.dart:136): no dimming. There is no edge shadow and **no back swipe detector**: on Android the only back gesture is the system's. (The Cupertino builder adds its own detector; this one adds none.)
- The doc comment of the builder says it falls back to FadeForwards on other platforms. The code has no platform check: the fallback is by `popGestureInProgress` alone, and only Android's engine sends the gesture.

### 17.2 Constants (all sourced)

| Name | Value | Source |
|---|---|---|
| kTransitionMilliseconds (push and pop) | **450 ms** | material/page_transitions_theme.dart:470; reverse = forward, widgets/routes.dart:148 |
| _transitionCurve | Curves.easeInOutCubicEmphasized | page_transitions_theme.dart:486 |
| Top page slide | Offset(0.25, 0) ↔ zero, fraction of the page width | :381-390 |
| Bottom page slide | zero ↔ Offset(-0.25, 0) | :489-498 |
| _fadeInTransition | 0 → 1 over Interval(0.0, 0.75), linear | :501-504 |
| _fadeOutTransition | 1 → 0 over Interval(0.0, 0.25), linear | :507-510 |
| Background while the secondary animation runs | ColorScheme.surface | :547-552 |
| Curves.easeInOutCubicEmphasized | ThreePointCubic((0.05,0),(0.133333,0.06),(0.166666,0.4),(0.208333,0.82),(0.25,1)) | animation/curves.dart:1772-1778 |
| Curves.easeOut | Cubic(0.0, 0.0, 0.58, 1.0) | curves.dart:1623 |
| _kMinScale | **0.90** | material/predictive_back_page_transitions_builder.dart:342 |
| _kDivisionFactor, _kMargin | 20.0, 8.0 lp (shift = extent/20 − 8) | :343-344 |
| _kYPositionFactor | 0.1 | :345 |
| _kCommitMilliseconds | **400 ms**, as Interval(0.0, 400/450, curve: easeInOutCubicEmphasized) | :353-359 |
| _kDeviceBorderRadius | 32.0 lp | :365 |

The comments in the source say that 450 ms, 400 ms, the y curve and the radius were set by eye on a Pixel 9 with Android 16, and that native Android uses 800 ms with springs Flutter does not have (page_transitions_theme.dart:466-469).

### 17.3 Push and pop (page_transitions_theme.dart:364-425, 512-553)
One AnimationController per route, linear: push `forward()` 0→1, pop `reverse()` 1→0, 450 ms each (times the remaining fraction when it starts midway). The page below gets the same controller as its `secondaryAnimation`. With E = easeInOutCubicEmphasized, v the controller value and W the page width:
```
Push (status forward):
  top:     dx = 0.25·(1 − E(v))·W          opacity = min(v / 0.75, 1)
  bottom:  dx = −0.25·E(v)·W               opacity = max(1 − v / 0.25, 0)
Pop (status reverse), r = 1 − v:
  top:     dx = 0.25·E(r)·W                opacity = max(1 − r / 0.25, 0)
  bottom:  dx = −0.25·(1 − E(r))·W         opacity = min(r / 0.75, 1)
At rest: top (0, 1); a covered page is at −0.25·W with opacity 0 (and offstage).
Behind the bottom page, while its secondary animation is animating: a box in ColorScheme.surface that does not move.
```
How this comes about:
```dart
// page_transitions_theme.dart:394-423   (animation: the route's own)
DualTransitionBuilder(animation: animation,
  forwardBuilder: FadeTransition(_fadeInTransition) > SlideTransition(_forwardTranslationTween),
  reverseBuilder: FadeTransition(_fadeOutTransition) > SlideTransition(_backwardTranslationTween),
  child: _delegatedTransition(context, secondaryAnimation, backgroundColor, child))
// :518-539   (animation: ReverseAnimation(secondaryAnimation))
DualTransitionBuilder(animation: ReverseAnimation(secondaryAnimation),
  forwardBuilder: FadeTransition(_fadeInTransition) > SlideTransition(_secondaryForwardTranslationTween),
  reverseBuilder: FadeTransition(_fadeOutTransition) > SlideTransition(_secondaryBackwardTranslationTween))
```
`DualTransitionBuilder` (widgets/dual_transition_builder.dart:95-171) gives its forward builder the animation while the effective status is dismissed or forward (the reverse builder then sits at 0), and gives its reverse builder `ReverseAnimation(animation)` while it is reverse or completed (the forward builder then sits at 1). The opacities multiply and the translations add.

**Details**
- **A transition that is turned around runs backwards as it is** (dual_transition_builder.dart:121-151): the effective status changes only at an end. A pop during the push therefore plays the push formulas with v falling, not the pop formulas. `androidroute --reverse --start 0.5` is this case.
- The fades are linear in v, not curved; only the slides use the curve. The bottom page is invisible after the first quarter (112.5 ms of a push), the top page opaque after three quarters.
- The fades apply to the page as a whole (`FadeTransition`, a layer), not to each widget in it.
- `SlideTransition` moves hit testing with the page (`transformHitTests` true), unlike the Cupertino parallax.
- `Tween.transform` returns `begin` and `end` exactly at 0 and 1 (animation/tween.dart:362-370), `Interval` clamps before it applies its curve (curves.dart:176-183), and `ThreePointCubic` uses the same bisection as in section 6.
- The durations are set on the controller at `didPush` and `didPop` (page.dart:118-133).

### 17.4 The back gesture (predictive back)

Android 14 or later reports a back gesture as a start, progress events, and a commit or a cancel. **The system decides** between the last two; the framework has no velocity or position rule.
```
// widgets/binding.dart:996-1037: every observer whose handleStartBackGesture returns true gets the rest;
//   if none does, the commit is an ordinary pop (handlePopRoute)
// predictive_back_page_transitions_builder.dart:215-217, 248-282   (_PredictiveBackGestureDetector)
enabled  = route.isCurrent && route.popGestureEnabled      // not the first route, own animation completed (routes.dart:1913-1936)
start:   if !event.isButtonEvent && enabled: route.handleStartBackGesture(progress: 1 − event.progress)
update:  route.handleUpdateBackGestureProgress(progress: 1 − event.progress)
cancel:  route.handleCancelBackGesture();  start and current event = null
commit:  route.handleCommitBackGesture();  start and current event = null
// widgets/routes.dart:566-620   (TransitionRoute)
handleStartBackGesture:           controller.value = progress;  navigator.didStartUserGesture()
handleUpdateBackGestureProgress:  if isCurrent: controller.value = progress
cancel -> _handleDragEnd(animateForward: true):   if isCurrent && !controller.isCompleted: controller.forward()
commit -> _handleDragEnd(animateForward: false):  if isCurrent: navigator.pop();
                                                  if controller.isAnimating: controller.reverse(from: 1.0)
then: if controller.isAnimating: didStopUserGesture() at the controller's next status change, else at once
```
So during the gesture the controller value is v = 1 − progress. On a cancel it runs linearly back to 1 in 450 ms · progress. **On a commit it jumps to 1 and runs to 0 in the full 450 ms**, whatever the progress was; the transition hides the jump (below). If the gesture was at progress 1 (v = 0), the pop removes the route at once.

What is drawn (`_PredictiveBackSharedElementPageTransition`, :337-534), with W×H the screen (`MediaQuery.sizeOf`), b the "bounce" and I(t) = E(clamp(t / (400/450), 0, 1)):
```
Transform.scale(scale, about the page's centre) > Transform.translate(offset) > Opacity > ClipRRect(radius) > page

Before the commit (phases start, update, cancel; :423-457, :510-527):
  b       = 1 − v                                   (= progress)
  scale   = 1 − 0.1·b
  offset  = (±(W/20 − 8)·(1 − v),  yShift)          + for a gesture from the left edge, − from the right
  opacity = 1
  radius  = 32·b
  yShift  = clamp(easeOut(clamp(|dy| / H, 0, 1))·sign(dy)·(H/20 − 8),  ±(H/20 − 8))      (:406-420)
            dy = touch y of the current event − touch y of the start event; 0 once they are null (after a cancel)

After the commit (:428-446), v running from 1 to 0; b0 and offset0 are what the last built frame showed:
  a       = I(1 − v)                                (0 → 1 within the first 400 ms)
  b       = b0·I(v)                                 (stays for 50 ms, then b0 → 0)
  scale   = 1 − 0.1·b
  offset  = offset0 + ((H·0.1, 0) − offset0)·a      (the x end is a tenth of the HEIGHT, :445)
  opacity = 1 − a
  radius  = 32·b
```
On the screen the page's top left corner is at `centre + scale·(offset − centre)`: the translation lies inside the scale.

**Details**
- The page below is drawn in place, at full size and opacity, during the gesture and both animations after it; there is no surface-colored box then. It becomes visible because the top route's status leaves `completed` when its value is set (the overlay entry is no longer opaque, routes.dart:293-308).
- **The y shift jumps to 0 on a cancel**: the events are set to null (:273), `_getYShiftPosition` then reads 0 (:407-408), and only x, scale and radius animate back. On a commit the y runs to 0 with the curve, from `_lastDrag`.
- **Unit of the touch offset:** the engine passes `BackEvent.getTouchX()/getTouchY()` on unchanged (`engine/src/flutter/shell/platform/android/io/flutter/embedding/engine/systemchannels/BackGestureChannel.java:114-124`), which are physical pixels, while H is in logical pixels. On a screen with 2.6 pixels per lp the y shift therefore grows 2.6 times as fast as the formula suggests and reaches its maximum sooner. The values "set by eye" include this. The port passes the system's value on as it is, like the engine.
- A start event counts as a button, not a gesture, if it has no touch offset, or progress 0 and the offset (0, 0) (services/predictive_back_event.dart:82-89). Then, and while the route's own animation runs (a push, a pop), there is no preview; the commit pops the route with the ordinary transition (binding.dart:1018-1027).
- `_lastBounceAnimationValue` and `_lastDrag` are taken in `build` (:510, :516-519). A progress event and the commit that arrive within one frame leave them at the previous frame's values.
- The commit's end position (H/10, 0) and the last 50 ms do not show: the page is transparent from 400 ms on.
- The swipe edge is read when the transition's state is created, at the start (:450-454); the commit ends at +H/10 for both edges.
- If the theme's platform changes during a gesture, the gesture keeps its transition (page_transitions_theme.dart:914-921).
- `PredictiveBackFullscreenPageTransitionsBuilder` (:125-170, :542-709) is another transition, not the default; not covered.

### 17.5 Porting to Qt
1. One controller per route as in section 6; only the duration (450 ms) and what is drawn differ. The effective status of the two `DualTransitionBuilder`s is latched like `CurvedAnimation`'s direction: from the start of a run until an end is reached.
2. Qt Quick's `opacity` goes to each child of an item, which shows a page's background through its content. The page has to be drawn into a layer while it is translucent (`layer.enabled`), and the round corners need a mask on that layer (`MultiEffect`), since `clip` cuts rectangles only.
3. An item's `scale` leaves its position alone, Flutter scales the translation too: set the item's position to scale·offset.
4. The surface-colored box behind the bottom page is needed: without it the window shows through while both pages are translucent.
5. Use the system's decision for commit and cancel; do not apply the back swipe's velocity rule.
6. No edge strip. With gesture navigation the system owns the screen's edges anyway.

### 17.6 Reference commands and cross-check

| Command | Purpose |
|---|---|
| `androidroute --forward` / `androidroute --reverse [--start V] [--width 430]` | push or pop: controller, then x, y, scale, opacity, radius of the top and of the bottom page (`--start`: a pop during the push, from that controller value) |
| `predictiveback --width 430 --height 932 --progress 0.5 --touch-dy 100 [--edge right]` | what the gesture shows at that progress, one row |
| `predictiveback ... --commit` / `predictiveback ... --cancel` | the animation after the system's decision, from that state |

x and y are the page's top left corner on the screen in lp, the radius is in the page's own (unscaled) lp.

**Cross-check against real Flutter.** `flutter test` ran on 2026-12-01 in a scratch project with SDK 3.41.7: widget tests with a `MaterialApp` whose theme platform is Android, two `MaterialPageRoute`s at 430×932 lp and dpr 3, frames every 1 ms. The back gesture was sent as the engine sends it, as method calls on the `flutter/backgesture` channel. Read back per frame: the pages' corners through `localToGlobal`, the product of the `FadeTransition` and `Opacity` widgets above each page, and the `ClipRRect`'s radius. Compared with this script: push, pop, a pop during the push, nine gesture states from each edge (progress 0 to 1, touch up to 5000 above and below its start), commit and cancel from progress 0.5, 0.2 and 1.0. Row counts match; values deviate by at most 5e-8, which is the rounding of the test's output (10 significant digits). As in section 6, the new page is offstage in the first push frame, and the frame in which the controller reports its end shows the final state.

### 17.7 Not sourced or not covered
- **What the system sends:** event rate, the progress as a function of the finger's travel, and when it commits are Android's, not the framework's.
- **Comparison with native Android:** the goal was to replicate Flutter, which by its own comments approximates Android 16 by eye.
- **Not covered:** `PredictiveBackFullscreenPageTransitionsBuilder`, the older builders (Zoom, OpenUpwards, FadeUpwards), `fullscreenDialog` routes, routes that are not opaque, hero flights, a custom `backgroundColor`, right-to-left layouts, and a route that is not the current one when the gesture ends beyond what 10.4 states.

---

## 18. Trackpad scrolling on macOS

What a Scrollable does on `TargetPlatform.macOS` when two fingers scroll on a trackpad. The engine paths are relative to `engine/src/flutter/shell/platform/darwin/macos/framework/Source/` of the same checkout.

### 18.1 Which classes apply

```
// widgets/scroll_configuration.dart:217-218, 230-232, 249-250
velocityTracker = MacOSScrollViewFlingVelocityTracker
physics         = BouncingScrollPhysics(decelerationRate: fast, parent: RangeMaintainingScrollPhysics())
// widgets/scroll_configuration.dart:29-37, 120: ScrollBehavior.dragDevices contains the trackpad
```

### 18.2 From NSEvent to pointer events (engine)

```
// FlutterViewController.mm:926-928   scrollWheel: -> dispatchGestureEvent:
// FlutterViewController.mm:604-612   phase MayBegin or Began -> kPanZoomStart, Changed -> kPanZoomUpdate,
//                                    Ended or Cancelled -> kPanZoomEnd, no phase and no momentum -> a
//                                    scroll signal (the mouse wheel)
// FlutterViewController.mm:613-622   momentum events are dropped: "the framework will generate scroll momentum"
// FlutterViewController.mm:646-656   a second kPanZoomStart (Began after MayBegin) is not sent
// FlutterViewController.mm:714-727   pan_y = sum of scrollingDeltaY (times contentsScale; the framework
//                                    divides by the device pixel ratio), so the pan is the travel since the start
// FlutterViewController.mm:942-968   a touch within 50 ms of a momentum event sends ScrollInertiaCancel
```
`scrollingDeltaY` already follows the system's scroll direction (natural scrolling): content follows the fingers like a touch.

### 18.3 Into the drag (framework)

```
// gestures/recognizer.dart:209-226     addPointerPanZoom; the default addAllowedPointerPanZoom does nothing,
//                                      so a tap recognizer never joins the arena of a pan-zoom
// gestures/monodrag.dart:441-448       DragGestureRecognizer.addAllowedPointerPanZoom: tracks the pointer
// gestures/binding.dart:529-530        PointerPanZoomStartEvent closes the arena
// gestures/arena.dart:254-255          one member: it wins (microtask)
// gestures/monodrag.dart:796-815       _checkDrag: onStart; DragStartBehavior.start drops nothing (no travel yet)
// gestures/monodrag.dart:656-667       the tracker gets the pan: (0, 0) at the start, `pan` at each update
// gestures/monodrag.dart:672-676       an update's delta is panDelta
// gestures/monodrag.dart:724-726       PointerPanZoomEndEvent ends the drag (_checkEnd, 875-900)
// gestures/events.dart:2552-2563       the slop of a trackpad would be kTouchSlop (18), only with competitors
// widgets/scroll_position_with_single_context.dart:264-276   drag: carriedMomentum and the 3.5 lp threshold
// widgets/scroll_activity.dart:538     DragScrollActivity.shouldIgnorePointer is false for a trackpad
// widgets/scrollable.dart:799-801      the recognizer takes minFlingDistance/-Velocity and maxFlingVelocity
//                                      from the physics
```
So the vertical drag is alone in the arena and starts at the pan-zoom start, with the hold first (`onDown`); the overscroll friction, the start threshold, the carried momentum and the end follow section 3 and 4 with the fast values below. The drag and the fling it leaves (whose flag comes from the drag, scroll_position_with_single_context.dart:149-157) do not ignore pointers.

### 18.4 The fast deceleration rate

| What | normal | fast | Source |
|---|---|---|---|
| frictionFactor base | 0.52 | **0.26** | widgets/scroll_physics.dart:701-707 |
| easing back from an overscroll | with friction | **1:1** | widgets/scroll_physics.dart:730-732 |
| constantDeceleration of the fling | 0 | **1400 lp/s²** (times the velocity's sign) | widgets/scroll_physics.dart:765-766; physics/friction_simulation.dart:50 |
| maxFlingVelocity | 8000 | **64000** (kMaxFlingVelocity · 8) | widgets/scroll_physics.dart:804-807 |
| spring | mass 0.5, stiffness 100, ratio 1.1 | **mass 0.3, stiffness 75, ratio 1.3** | widgets/scroll_physics.dart:810-816 |
| minFlingVelocity, threshold, carriedMomentum, drag 0.135, 5000 transfer limit | | the same | :777, :801, :793-796; widgets/scroll_simulation.dart:53, 81 |

FrictionSimulation with a constant deceleration `c` (physics/friction_simulation.dart:40-142):
```
x(t)  = x0 + v·D^t/ln D − v/ln D − (c/2)·t²
dx(t) = v·D^t − c·t
_finalTime: 10 Newton steps on dx = 0 from 0 (:51-57); beyond it x = finalX = x(_finalTime), dx = 0
```
BouncingScrollSimulation passes `c` to its friction part only (widgets/scroll_simulation.dart:52-57); the spring part is unchanged apart from the spring itself.

### 18.5 macOS velocity tracker (gestures/velocity_tracker.dart:416-470)

The iOS rule of section 4.1 (the last four samples, the 40 ms rule, the offset over the last 20 samples) with other weights, from the oldest pair to the newest:
```
v = v(−2)·0.15 + v(−1)·0.65 + v(0)·0.2     // velocity_tracker.dart:436-439 (iOS: 0.6, 0.35, 0.05)
```

### 18.6 The mouse wheel

A scroll signal (widgets/scrollable.dart:953-983) goes to `pointerScroll` (widgets/scroll_position_with_single_context.dart:210-235): the position jumps by the delta, clamped to the edges, without an animation; the following `goBallistic(0)` finds nothing to do in range.

### 18.7 Porting to Qt

What Qt reports (Qt 6.11, `src/plugins/platforms/cocoa/qnsview_mouse.mm`, `scrollWheel:`): `ScrollBegin` for MayBegin or Began (a Began after a MayBegin comes as `ScrollUpdate`), `ScrollUpdate` for Changed, `ScrollEnd` for Ended or Cancelled (a Cancelled with its deltas cleared). `pixelDelta` is `scrollingDelta` as a `QPoint`, `angleDelta` twice that; the timestamp is in whole ms. A gesture with momentum ends in one of two ways: if Qt finds the momentum's first event already queued when the fingers lift, it drops the lift and reports the momentum's start as `ScrollUpdate`, then `ScrollMomentum`, then `ScrollEnd`; if not, it reports `ScrollEnd` at the lift, then `ScrollBegin` for the momentum's start, `ScrollMomentum` and `ScrollEnd`. Qt Quick hit-tests every wheel event on its own and accepts a `ScrollUpdate` with a null `angleDelta` that follows an accepted one without delivering it (`qquickdeliveryagent.cpp:937`).

The port (`PlatformScroller::wheelEvent`):
- `ScrollBegin`: the pan-zoom start. The fling stops (hold), the drag starts at once, without ignoring pointers, with Bouncing's carried momentum and start threshold. Not while a touch runs or the route ignores pointers.
- `ScrollUpdate`: a drag update with `pixelDelta.y` as the delta (`inverted()` is not needed: the delta already follows the system's direction, as Flutter's pan does). Under Bouncing the friction and easing of the fast rate apply.
- `ScrollEnd`, or the first `ScrollMomentum` of a gesture that had a `ScrollUpdate`: the pan-zoom end. The macOS tracker over the pan, the recognizer's limits (100, 18 lp, 64000), then the fast rate's fling or spring.
- A `ScrollMomentum` that comes right after a `ScrollBegin`, with no `ScrollUpdate` in between: that begin was the momentum's start (Qt's second way), not a finger. The fling it held goes on with its own simulation and time base, as if it had not been held.
- Every other `ScrollMomentum`: dropped.
- No phase, or a `ScrollUpdate` outside a gesture that began with `ScrollBegin`: `pointerScroll`, as before.

What the port does differently, on purpose or for lack of an equivalent:
- **Only the trackpad's drag has macOS's physics.** Flutter on macOS uses the fast rate and the macOS tracker for everything, Flutter on iOS uses the normal rate for a trackpad too. The port keeps iOS's physics for touches on every platform and uses macOS's for the trackpad's drag and everything that follows from it (its fling, its spring back, a spring after the content changed) until the next touch takes over. The physics `Clamping` keeps its own rules and plain tracker for a trackpad, as Flutter does on Android.
- **Qt's second way to end with momentum.** Flutter's engine never sees a begin for the momentum; the port recognizes it by the `ScrollMomentum` that follows it directly. The fling is held for the few ms in between: the frames that fall into that time are skipped, and the next frame shows the fling where it would have been.
- **Whole points.** Qt rounds `scrollingDelta` toward zero to whole points (`QPoint pixelDelta`); Flutter keeps the fractions. Very slow scrolls lose their fractional steps. Timestamps are whole ms, as for touches.
- **ScrollInertiaCancel** is not ported: the touch that would send it also sends MayBegin, which is a `ScrollBegin` and holds the fling.
- **Other platforms.** Qt reports `ScrollBegin` and `ScrollEnd` only on macOS (QWheelEvent::phase). Where a trackpad reports only `ScrollUpdate`, the port scrolls as with a mouse wheel; Flutter's engines on Windows and Linux have pan-zoom events of their own, which are not ported.
- **One pointer at a time.** A touch that starts during a trackpad drag ends the trackpad's part; the rest of that gesture is dropped. A trackpad gesture that begins while a touch runs is not taken.

### 18.8 Reference script and comparison

`tools/flutter_ref.py`: `overdrag --rate fast` (the trackpad's drag has no slop: leave out `--slop`), `fling --rate fast`, and the `macos_v`, `macos_offset`, `scroll_fling_v_macos` columns of `velocity`; `selftest` checks the fast spring, the fling with constant deceleration and its end, the fast friction and easing, the 64000 limit and the macOS weights. `tools/compare_physics.py` runs the scenarios `trackpad-*` of the test host: drags past both edges and back, flings and a spring back with the fast rate, and three swipes (one beyond 8000 lp/s, one lifted after 45 ms) through the trackpad's drag, its tracker and its fling. `NativeExtrasTrackpadTest` sends wheel events with phases to a window (offscreen): the drag, the fling, the overscroll and spring back, a begin during a fling, both ways to end with momentum, the touch taking over, and the mouse wheel. The fast rate and the macOS tracker of the script were not cross-checked with `flutter test`.

## 19. Pages side by side: TabBarView

A `TabBarView` is a `PageView` with `PageScrollPhysics` over `ClampingScrollPhysics` (material/tabs.dart, `_TabBarViewState.build`), on every platform. The physics of the platform stay below them, and what `ClampingScrollPhysics` does not define itself comes from there. Read and measured with Flutter 3.47.9.

| Question | Flutter | `PageScroller` |
|---|---|---|
| When the drag wins | 18 lp sideways, also with a trackpad; the travel so far is dropped | the same |
| A vertical list in the page | wins at 18 lp up or down, and a tie, as it lies deeper | the same |
| A horizontal list in the page | always wins, also at its end; not if its content fits | the same |
| The back swipe's strip | wins a tie, as its recognizer lies over the page | a press there is the navigator's |
| Start threshold 3.5 lp, carried momentum, velocity tracker, least speed of a fling | the platform's: Bouncing's on iOS, Clamping's on Android | the same |
| The first and the last page | `ClampingScrollPhysics.applyBoundaryConditions`: the pages stop, and what was pulled beyond is not given back first | the same |
| The lift | `PageScrollPhysics._getTargetPixels` (widgets/page_view.dart:590): half a page further in the direction of a velocity beyond the tolerance, then the nearest page | the same |
| The way there | `ScrollSpringSimulation` with the physics' spring and the finger's velocity | the same |
| A finger on moving pages | holds them; their content ignores pointers until the spring or `animateToPage` is done (`shouldIgnorePointer`, widgets/scroll_activity.dart:660, 791), so the drag wins at the touch down | the same on the page they leave; on the page they go to, once that is decided, a touch as on resting pages (deliberate deviation, below) |
| A tap on a tab | `animateToPage`, 300 ms, `Curves.ease` (bisection, error 0.001) | `goTo(page, 300)` |
| A tab further away | jumps next to it first (`_warpToNonAdjacentTab`) | left to the app |
| Another width | keeps the page (`_PagePosition.applyViewportDimension`) | the same; pages on their way are there at once |
| Android's stretch at the first and the last page | `StretchingOverscrollIndicator` | not ported |

Flutter on macOS uses the fast rate for a finger, too; the port does so only for the trackpad, see section 18.7.

Deliberate deviation in the port: once the way is decided (the finger has lifted, or `goTo()` runs), a finger on the page the pages go to is not caught by them. It competes as on resting pages: its tap reaches the page's row while the pages go on, and 18 lp sideways it takes the pages again, from where they are (the travel so far is dropped, as at rest). A finger on the page they leave holds them, as in Flutter. Measured in `NativeExtrasPageScrollerTest` at a device pixel ratio of 3 (offscreen, a swipe of 150 lp in 200 ms): Flutter's spring is done 800 ms after the lift, while the pages are within 1 lp of their place from about 680 ms; until then a tap on the new page did nothing but hold the pages, which then set out again, so the rest came at about 930 ms. Now the tap counts at every moment of the way, and the pages rest at 800 ms as before; their curves are unchanged (`PageScroller::onDecidedPage`; `tapOnTheDecidedPage`, `tapOnTheDecidedPageOfGoTo`, `decidedPageTakenAgain` and `mouseOnTheDecidedPage`).

`NativeExtrasPageScrollerTest` has Flutter's positions for 11 moves of a finger on iOS and on Android, 5 of a trackpad on macOS and a tap on a tab, each with the frames after it; the port meets them to 0.0015 lp. They were read with a widget test that moves a `TabBarView` of three lists and logs the position after every event and every frame of 16 ms.

## 20. The system's text size on iOS: textScaleFactor

Unlike the sections above, this one comes from the Flutter **engine**, not the framework:
`engine/src/flutter/shell/platform/darwin/ios/framework/Source/FlutterViewController.mm`,
`- (CGFloat)textScaleFactor`, lines 2288-2345 at tag `3.41.7` (the same checkout; online at
`https://raw.githubusercontent.com/flutter/flutter/3.41.7/engine/src/flutter/shell/platform/darwin/ios/framework/Source/FlutterViewController.mm`).
The engine sends the factor to the framework in its settings message (`textScaleFactor`,
:2279), where it becomes the `MediaQuery`'s text scale (`MediaQueryData.fromView`:
`SystemTextScaler`; `MediaQueryData.textScaleFactor` is its deprecated getter).

- It reads `UIApplication.preferredContentSizeCategory`. In an app extension, which has no
  `sharedApplication`, it returns 1.0 (`FlutterSharedApplication.application` is nil there:
  `FlutterSharedApplication.mm:16-31`, the `NSExtension` key of the main bundle's Info.plist).
- Body sizes per step, "approximating Apple's typography guidelines" (:2299-2314): extra small
  14, small 15, medium 16, large 17, extra large 19, extra extra large 21, extra extra extra
  large 23; accessibility medium 28, large 33, extra large 40, extra extra large 47, extra
  extra extra large 53.
- The factor is the step's size over 17, the size of large, the default (:2316-2341); any
  other value, `UIContentSizeCategoryUnspecified` among them, gives 1.0 (:2342-2344).
- Linear, no limit, and no check whether the app wants the accessibility sizes.

Port: `src/text/textscale_p.h` (the table), `src/text/textscale_ios.mm` (UIKit's steps and the
app extension check). `NativeExtrasTextScaleTest` checks the twelve factors against these
literal numbers. There is no reference script in `tools/` for it: the table is constant, with
nothing to simulate ([decision 0044](decisions/0044-system-text-size-as-a-factor.md)).
