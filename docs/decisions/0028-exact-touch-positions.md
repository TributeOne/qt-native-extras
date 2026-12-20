# 0028. Exact touch positions come from a gesture recognizer of our own

Status: accepted (2026-12-12); "Qt's events themselves stay as they are" superseded by
[0042](0042-exact-positions-in-qt-events.md)

## Context

Qt's iOS plugin rounds each touch to whole points and its time to whole milliseconds
(`quiview.mm:446`, Qt 6.11.3), and `QEventPoint` carries nothing more exact. Flutter passes
on what UIKit reports. With rounded positions the content under a slow finger moves in
uneven steps, the measured speed of a fling is off by a few percent, and a short fling can
fall below the distance Flutter requires of one.

Options:

1. Change Qt. The right place, but an app that uses these modules would need a patched Qt.
2. Replace `-[UIWindow sendEvent:]` or the methods of Qt's view. This reaches into classes
   that are not ours, for every app that links the module.
3. A gesture recognizer on the window that never recognizes anything and only notes the
   touches. Public API; UIKit shows it each touch before the view gets it.

## Decision

Option 3. The recognizer records position and time of every touch. `PlatformScroller` looks
up the touch that belongs to an event point by the event's time and the rounded position,
and uses the exact values. If none matches, it uses Qt's values. Qt's events themselves stay
as they are.

It is on whenever a `PlatformScroller` exists, without a switch: it corrects an error and
changes nothing an app could rely on.

## Consequences

- Measured on an iPhone, 50 drags by hand: 99 % of the scroller's 1380 moves used the
  recorded touch, the rest Qt's values. Slow and medium drags then were as even as
  Flutter's: a step differed from its neighbors by 18 and 12 % on average in both.
- Only `PlatformScroller` uses the exact values. The back swipe, the controls and the app's
  own handlers still get Qt's rounded positions.
- Each shown `QWindow` gets one more gesture recognizer on its `UIWindow`.
- The lookup depends on how Qt rounds. If Qt changes that, the lookup finds nothing and the
  scroller falls back to Qt's values, which then are exact already.
- Once Qt passes exact positions on, the recorder can go.
