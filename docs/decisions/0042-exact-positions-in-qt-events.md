# 0042. Qt's touch events carry the exact positions

Status: accepted (2026-12-20)

## Context

Qt's iOS plugin rounds every touch to whole points and its time to whole milliseconds
(`quiview.mm`, Qt 6.11.3). UIKit reports steps of a third of a point, one device pixel.
Since [0028](0028-exact-touch-positions.md) TouchPrecision records the exact touches, but
only the scrollers used them. Every other item that follows a finger got Qt's positions: in
a slow drag the scene position stayed put for three events and then jumped by a point, so a
swipe row, a Slider, a sheet's drag or a DragHandler moved in stairs of one point. The
velocity Qt computes from those positions (`QEventPoint::velocity()`) was off as well:
measured on an iPhone, 17 to 78 pt/s for a finger at a constant 14 pt/s.

Options:

1. Change Qt. The right place, but an app would need a patched Qt.
2. Hand the exact values to each item that follows a finger. The toolkit cannot reach an
   app's own items and handlers, nor Qt Quick Controls' ones.
3. Correct the events: put the exact positions into the points of each touch event before
   Qt Quick delivers it, so that every item gets them through Qt Quick's own delivery.

Where the correction can sit, before `QQuickWindow::event` and its `QQuickDeliveryAgent`:

- A filter on each window: it would run after filters installed later on the window (Qt
  Quick Controls' overlay installs one that delivers touches itself while a popup is open).
- The window system's event handler (`QWindowSystemInterfacePrivate`): there is only one per
  application, and the positions are taken from it before Qt computes its velocity from
  whole milliseconds anyway.
- An application event filter: it runs before every filter of the window and before the
  window itself, after Qt Gui (`QGuiApplicationPrivate::processTouchEvent`) has updated the
  device's persistent points.

## Decision

Option 3, in an application event filter that `TouchPrecision::start()` installs. Among
the application's filters the one installed last runs first, so each call of `start()` moves
it ahead again, and the toolkit's own application filters that read touch positions
(`PlatformScroller`'s `WindowPointerFilter`, `HeldPresses`) call `start()` after they
install theirs.

A replay is left as it is: a press that `PlatformScroller` or a style's row
(qt-quick-material3's `SwipeArea`) held back and sends again with
`QCoreApplication::sendEvent`, with the original point and timestamp, and the copy of the
release that may go with it. Such a copy holds the positions of an earlier event and no
news of the finger, while the device's persistent point belongs to the event Qt Gui is
delivering, often the very one in whose delivery the copy is sent. Corrected like a fresh
press, the copy wound the finger's persistent point and track back to the press: the event
in flight then reached Qt Quick at the press position (a sideways list got the move that
passes its slop there, and lost that move's way), and the next velocity was averaged since
the press.

What makes a replay (`TouchPrecision::isReplay`), decided by the correction's filter, which
runs first, for every touch event to a `QQuickWindow`, with or without records:

- an event the toolkit sends while it marks its own replay (`TouchPrecision::Replaying`,
  around `PlatformScroller`'s replay of a held press);
- a `TouchBegin` that is not spontaneous and whose pressed points all repeat a press seen
  before, same device, point id and timestamp: a copy keeps the original's timestamp;
- after such a `TouchBegin`, the device's events that are not spontaneous and no newer than
  the last real event (the copy of the release, sent from inside the release's delivery).

Every other event is real. Not being spontaneous is not enough: a host that forwards the
touches to its window sends each with `QCoreApplication::sendEvent` too, which clears the
flag, but with its own new timestamp (`QQuickWidget` hands its widget's touches to its
offscreen `QQuickWindow` so, as does an embedder on `QQuickRenderControl`). A first version
skipped every event that was not spontaneous: in such a host no touch was corrected, no
list scrolled, and `HeldPresses` counted no finger. A cancel is never a replay. The touches
of the system and QTest's come through `QWindowSystemInterface` and are spontaneous.

`PlatformScroller`'s window filter and `HeldPresses` read the same classification.

For each point of a touch event to a `QQuickWindow` that is no replay and has a record, the
filter sets:

- the global, scene and window-local position, shifted by what the plugin rounded away;
  Qt Quick then localizes the exact scene position into every item;
- the global press position, at the press; Qt carries it on from the persistent point to
  every later event (`QMutableEventPoint::update` detaches from it), so drag thresholds
  measured from the press agree with the travel;
- the last global position and the velocity, by Qt's own rules (`QMutableEventPoint::update`
  and `setTimestamp`, Qt 6.11.3) applied to the exact positions and the exact (fractional
  millisecond) times: the last position is where the finger was before its position last
  changed; the time runs from the finger's last event, moved or not; the velocity is 0.7 of
  the way between the two over that time, and none when no time passed. Qt's filter weighs
  the newest velocity by 0.7 and the one before by 0.3, but `update()` has just reset the
  one before to the platform's, none on iOS: in effect Qt reports 0.7 of the newest
  velocity, with no memory. On positions and times that happen to be whole, the corrected
  velocity is the one stock Qt reports (`velocityAsQt` in `touchcorrectiontest.cpp`, also
  for a rest followed by a lift, a repeated position, uneven times and two fingers). A
  small track per finger holds the exact position, the last position, the time and the
  velocity. Reusing the scroller's velocity tracker was the other choice; it lives in the
  physics module, estimates per drag, not per event, and would have tied the core to it.

  A first version kept 30 % of the last velocity across events. It reported a fling for a
  finger that stopped for a second and lifted (612 pt/s where stock Qt reports 12), and
  1.43 times Qt's scale on iOS only; thresholds tuned on Qt's numbers would have behaved
  differently there.

A finger that the system reports no move for, a stationary point beside a moving one, stays
at its last exact position instead of going back to Qt's whole point, and gets its velocity
by the same rules, with the exact time of the event from the moving finger's record. Its
velocity is the one stock Qt reports, no more: none while it has not moved since its press;
after a move, Qt's rule keeps its last step (the last position changes only with the
position) over the time since the event before, so at a steady rate of events it reads the
same value for as long as it rests (0.7 x 4 pt / 8 ms = 350 pt/s after a last step of 4 pt;
`velocityAsQt`, "two fingers, one rests after moving"). The first version kept the velocity
Qt computed from the rounding remainder, up to 60 pt/s for a finger that never moved; that
one is gone, the stale value after a move is Qt's own and stays.

The same values go into the device's persistent point (`QPointingDevicePrivate`), from which
Qt makes the next event's point and which holds the press and grab positions, before the
event is delivered, never after. Where the event's point shares its data with it, the
values are simply set twice.

This uses private API of Qt Gui, as of Qt 6.11.3: `QMutableEventPoint` (`qeventpoint_p.h`)
and `QPointingDevicePrivate` (`qpointingdevice_p.h`). Both are to be rechecked, with
`tests/auto/touchcorrectiontest.cpp`, at every Qt upgrade.

Without a record nothing changes: off iOS nothing is recorded, and the filter returns at
once. Nor does a replay change anything (see above).

A popup window: Qt Gui 6.11.3 hands every touch to an open popup window (`Qt::Popup`), and
the window under the finger gets none, so no touch is corrected twice
(`popupCopyLeavesTheMainWindowAlone` checks it: the main window's item gets nothing, or the
same values as without the popup).

The filter is a child of the application; `TouchPrecision` holds it by a `QPointer` and makes
it again under a new application (a test runner or an embedder that makes its application
again: `touchcorrection-newapp`).

`TouchPrecision::find()` also matches a point that the filter has corrected, with no
offset left and the exact time, which a point cannot hold (whole milliseconds). The
scrollers thus keep their exact times for the velocity of a fling, and add no offset twice.

## Consequences

- Every item gets the finger's exact position on iOS: rows, Sliders, sheets, DragHandlers
  and an app's own handlers move in device pixels, as under Flutter, and their velocity is
  steady, on Qt's scale (`touchcorrectiontest.cpp`: 14 pt/s at steps of a third of a point,
  9.8000 = 0.7 x 14, where Qt's own estimate jumps from 17 to 78 on an iPhone).
- A replayed press changes nothing (`replayedPressChangesNothing`: nested in a move, in the
  release, in a second finger's press, at rest); a held press with records reaches a
  sideways list (0032) and a row (0043) at the exact move
  (`sidewaysListExactHeldPress` in `pressthroughtest.cpp`,
  `sidewaysWithoutPressAtOnceExact_rowKeepsTouch`, `exactTapLiftedBeforeTimeout_*` and
  `replayedPress_noSecondArenaNoHold` in `swiperowtest.cpp`). `PlatformScroller`'s window
  filter and `HeldPresses` pass such copies by too: no arena and no hold of their own, no
  finger counted twice.
- A touch that a host forwards is real: it is corrected (`forwardedTouchIsCorrected`), the
  scroller follows it and `HeldPresses` counts it (`forwardedTouch_listScrolls`,
  `forwardedPressIsAFingerForThePageChange` in `swiperowtest.cpp`).
- [0041](0041-arena-slops-on-delivered-positions.md) still holds: the scroller judges its
  slops on the positions Qt delivers, and these are now the exact ones on iOS. The scroller
  and the content's items again see the same positions, as in Flutter's arena; the travel
  that 0041 measured without TouchPrecision's offset is now exact, with an offset of zero.
  `preciseAhead_*` in `swiperowtest.cpp` keep their outcomes where the exact way and Qt's
  agree on the direction: the row keeps the touch and the list stays. Two of their
  expectations follow the exact way now: a row's travel is the exact one (120 plus the
  lead, not 120), and a diagonal that is at 45 degrees on Qt's whole points but steeper on
  the finger's exact way goes to the list also with DragFilter's rule
  (`preciseAheadDiagonalSteeperThan45_listScrolls`, formerly
  `preciseAheadDiagonalAt45_dragFilterRowKeepsTouch_firmOnlyListScrolls`): the row now sees
  that steeper way and lets its grab go.
- `exacttouchtest.cpp` proves the scroller's side: `scrollerGetsTheCorrectedTouch` (the
  corrected point, its exact time, no offset twice), `evenSteps` (steps exact to 1e-6) and
  `flingSpeed` (the fling as Flutter's tracker gets it from the exact way and time). Without
  the wider `find()`, `flingSpeed` failed: the scroller fell back to whole milliseconds.
- An application filter that the app installs after the toolkit's last `start()` sees the
  touch as Qt rounded it; the items still get it exact.
- An item's `pressPosition` in a scaled or rotated parent is Qt's position plus the global
  way back to the press, untransformed. That is Qt's own rule, unchanged here; the scene
  press position is exact.
- The correction is on wherever `start()` was called: by a `PlatformScroller`, a
  `PageScroller` or a `PageNavigator` (its held presses). An app without any of them gets Qt's
  positions.
- Once Qt passes exact positions on, the filter finds no record that differs and can go
  with the recorder (0028).
