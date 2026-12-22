# 0045. The frame clock takes its time from Qt's display link on iOS

Status: accepted (2026-12-22)

## Context

All the toolkit's Flutter-style animations (`PlatformScroller`'s flings and stretch,
`PageScroller`, `PageNavigator`'s transitions, `Keyboard`'s inset) run on one clock,
`FrameClock` (`src/core/frameclock.h`). It ticks once per frame from Qt Quick's animation
driver and used to take the time of each tick from `QElapsedTimer`: the wall clock at the
moment the tick ran.

When a tick runs is not when its frame is shown. Work before it on the GUI thread (a list row
being built while a list scrolls) delays a tick, and the frames still come on the display's
even grid. Measured on an iPhone at 120 Hz: ticks 7.9, 13.0 and 3.4 ms apart moved a fling
by 12.5, 20.2 and 5.1 px, and all three frames were shown 8.3 ms apart. About 10 % of the
frames of a fling in free flight were off the ideal curve by more than 1 px. The physics are
ported from Flutter and match it; what they were fed did not.

What Flutter does (3.41.7):

- The iOS engine takes both times from the display link: in
  `shell/platform/darwin/ios/framework/Source/vsync_waiter_ios.mm` (lines 116-137),
  `frame_start_time` is `CADisplayLink.timestamp` (the delay since then is subtracted from
  now, so a late callback still gets the vsync's time) and `frame_target_time` is that plus
  `targetTimestamp - timestamp`, when the frame being made will be shown. The refresh rate is
  read from each callback (line 130).
- `shell/common/animator.cc` (lines 114-118) hands the framework the target time
  (`OnAnimatorBeginFrame(frame_target_time, ...)`, `shell.cc` lines 1360-1372), and
  `lib/ui/window/platform_configuration.cc` (lines 430-441) passes it on as "the timestamp of
  the presentation", clamped so it never goes back.
- The framework's `SchedulerBinding.handleBeginFrame`
  (`packages/flutter/lib/src/scheduler/binding.dart`, lines 1226-1231) turns it into
  `currentFrameTimeStamp` (only shifted to an epoch and scaled by `timeDilation`,
  `_adjustForEpoch`, lines 1116-1124), which every frame callback gets (lines 1265, 1345) and
  a `Ticker` starts from (`ticker.dart`, lines 204, 276).

What Qt 6.11 offers: no presentation or vsync time in its public API. `QQuickWindow` has
`afterAnimating()` and `frameSwapped()` without a time stamp, `QWindow::requestUpdate()`
delivers an event "in sync with the display vsync" where possible, and `QQuickRenderControl`
leaves the timing to the application. The animation driver's time reaches a
`QAbstractAnimation` as whole milliseconds (Qt Quick Scene Graph, "Driving Animations").

Qt's display link on iOS (qtbase, tag v6.11.0):

- `QGuiApplication`'s constructor (`src/gui/kernel/qguiapplication.cpp`, lines 656-663) runs
  `QGuiApplicationPrivate::init()`, which calls `QCoreApplicationPrivate::init()` (line 1667);
  that calls `eventDispatcherReady()` (`src/corelib/kernel/qcoreapplication.cpp`, line 874),
  which calls `platform_integration->initialize()` (`qguiapplication.cpp`, lines 1646-1652).
- `QIOSIntegration::initialize()` (`src/plugins/platforms/ios/qiosintegration.mm`, lines
  77-79) calls `QIOSScreen::initializeScreens()`, which makes a `QIOSScreen` per `UIScreen`
  (`qiosscreen.mm`, lines 142-150). Its constructor creates the link, pauses it and adds it to
  the main run loop (`qiosscreen.mm`, lines 193-195):
  `[m_displayLink addToRunLoop:[NSRunLoop mainRunLoop] forMode:NSDefaultRunLoopMode]`. It is
  the only display link in the plugin's screen and integration code. Its callback delivers the
  windows' update requests (`deliverUpdateRequests()`, lines 308-345); `QIOSWindow` unpauses
  it for each `requestUpdate()` (`qioswindow.mm`, line 430), and it pauses itself after a frame
  that asked for no further one.
- The toolkit already swaps `-[CADisplayLink addToRunLoop:forMode:]` while the high refresh
  rate is enabled, to ask every link for 120 Hz ([0014](0014-high-refresh-rate-is-opt-in.md));
  an app enables it first in `main()`, before the `QGuiApplication`. So the first link added on
  the main thread after that is Qt's.

`CADisplayLink.targetTimestamp` is, in Apple's words, "when the next frame will be displayed",
on `CACurrentMediaTime()`'s clock.

## Decision

- `FrameClock` takes the target time of Qt's display link when it is known and fired for this
  frame, as Flutter does with `frame_target_time`. The physics and curves are unchanged.
- Recognising Qt's link: the method swap in `refreshrate_ios.mm` keeps one weak pointer to the
  first link added on the main thread after the first enable, and whether it went to the main
  run loop. It records only when the enable came before the application object; enabled later,
  Qt's link exists already, nothing is recorded and the clock follows the wall clock. The swap
  does nothing else differently (the range, the touch link, the layers after an activation).
- The clock uses the link only if it was added to the main run loop, has fired (time stamp
  above 0), is not paused, fired at most two refreshes ago (`now - timestamp <= 2 * duration`,
  the duration being the larger of `duration` and `targetTimestamp - timestamp`) and its target
  is later than the last frame's time. A wrong guess thus falls back to the old behaviour,
  never to a wrong time.
- Otherwise (other platforms, no link, a frame without it): the last frame's time plus the
  wall clock's step since the last tick. Every tick records its wall time. Where no link is
  known that is the wall clock at each tick, as before. Handing over from the link to the wall
  clock keeps the step as long as the wall clock's, without a jump by the link's lead; a target
  at or before the last frame is not taken, so the time never goes back. The first frame back on
  the link is one step off, by the difference of the delays of the last tick on the link and the
  last tick without it (shorter when the latter came later); accepted.
- The first tick of all is the link's target or the wall clock. After a pause (no
  subscribers) the first tick is the link's target, or the last frame's time plus the wall
  clock's step: on a platform without a link that is the wall clock, on iOS it keeps the link's
  lead, so the time does not go back.
- The time is taken once at the start of a tick, so every callback of a tick sees the same
  time; `frameTime()` outside a tick is the last frame's. `startTime()` and the rule that a
  subscriber added during a tick starts in the next frame stay as they were.
- The platform part sits behind `frameclock_p.h` (`frameclock_ios.mm`, `frameclock_stub.cpp`,
  picked by `src/core/CMakeLists.txt`); a test replaces it. `tests/auto/frameclocktest.cpp`
  (ctest `frameclock`) drives the clock with a fake wall clock and link: a delayed tick, the
  same target twice, an older target, a stale, paused, foreign or never fired link, the hand
  over in both directions, a pause, a rate change, the first frame, and a fling of the iOS
  physics on the measured tick gaps: 12 lp off the ideal curve on the wall clock, none on the
  link.

Flutter's code is mirrored in idea only; nothing of it is ported.

## Consequences

- On iOS with the high refresh rate, a delayed tick no longer changes how far a fling or a
  page moves in its frame. To be confirmed on a device with the frame log of a fling over a
  list that builds rows.
- Where no link is known (macOS, Android, offscreen, iOS without the high refresh rate or with
  it enabled late) nothing changes: the wall clock at the tick, with its uneven steps under
  delayed ticks.
- On iOS the clock's origin is `CACurrentMediaTime()` instead of the clock's own start;
  consumers only use differences of its times.
- An app with more than one screen: the first `UIScreen` Qt makes a screen for is the one whose
  link is used; a window on another screen gets that screen's frames timed by the first link's
  target while both run, or the wall clock.
