# 0041. The arena's slops are judged on the positions Qt delivers

Status: accepted (2026-12-20)

## Context

`PlatformScroller` follows a finger at its exact position, which TouchPrecision restores on
iOS ([0028](0028-exact-touch-positions.md)): up to half a point from the whole points that
Qt delivers, so a travel measured on it may be nearly a point longer or shorter than the
travel on Qt's positions. The content's items under the finger measure their own thresholds
on Qt's positions: a swipeable row or a Slider keeps its grab once its sideways travel passes
18, and the scroller's arena gives such a grabber the touch only if it kept its grab by the
scroller's next event.

The scroller judged its arena's slops (the tap's, the edge strip's, the sideways list's, the
vertical drag's) on the exact position. Where the exact travel passed 18 on the event on
which Qt's travel was 18 itself, the scroller's tap gave up and its one-event wait for the
grabber was spent on that event; the grabber saw no travel past 18 yet and did not keep, and
on the next event the scroller took the touch before the grabber saw it. On an iPhone a row
then never moved under a sideways swipe, at any speed. The vertical drag's slop flipped a
diagonal at 45 degrees from a row to the list the same way.

In Flutter, every recognizer of the arena sees the same event positions, as UIKit reports
them, so the content's recognizers and the scroll drag pass a slop on the same event.

Options:

1. Judge the slops on Qt's positions, the ones the content sees; follow the exact position
   for the drag's offsets and its velocity.
2. Give the content's items the exact positions too. Qt's events stay as they are
   (0028), and an app's own handlers could not be reached.
3. Widen the wait for the grabber to more events. Every grabber that does not keep would
   then hold the drag back longer, and the misalignment would only be hidden.

## Decision

Option 1. The thresholds that decide who wins against a content item are judged on the
event position as Qt delivers it (the travel since the press, without TouchPrecision's
offset); the exact position is used only for tracking: the drag's offsets, the samples and
the velocity.

## Consequences

- A row, a Slider or any item that keeps its grab at 18 on Qt's positions gets the touch on
  iOS as it does offscreen. `preciseAhead_*` in tests/auto/swiperowtest.cpp feed exact
  positions up to 0.9 points ahead of Qt's through `TouchPrecision::record`.
- The drag still starts on the exact position and moves the content by it, as before; only
  the event on which the arena decides follows Qt's travel, at most one event apart.
- The edge strip's slop now agrees with PageNavigator's own edge filter, which measures on
  Qt's positions as well.
- `PageScroller` still judges its sideways slop on the exact position. It takes the touch
  at once on a tie with a row, so the misalignment changes no outcome there; it is left as
  it is until a test shows otherwise.
