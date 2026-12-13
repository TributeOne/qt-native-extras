# 0032. A list that scrolls sideways in a scroller's content competes for the finger

Status: accepted (2026-12-13)

## Context

A page that scrolls with a `PlatformScroller` had a bar of tabs wider than the page. A finger
could not drag the bar. The scroller holds a press for 100 ms, and once the finger had travelled
18 lp in any direction the vertical drag was the last one left in the arena and won, although the
page had nowhere to go. After a rest of more than 100 ms the bar moved.

With the bar marked `pressAtOnce`, slow drags worked and quick ones did not: Qt's Flickable takes
the touch at the second move beyond its own threshold, and the scroller waits for one.

In Flutter the bar has a horizontal recognizer of its own in the same arena. It wins at 18 lp of
horizontal travel, the page at 18 lp of vertical travel.

Options:

1. Leave it to apps to mark such lists, and wait two moves for a Flickable. Every app with a bar
   of tabs has to know, and the buttons in it light up whenever the page is scrolled from there.
2. Find such lists under the finger and let them compete, as Flutter does.

## Decision

Option 2, always on in the `pressThrough` mode.

- What counts is a visible, enabled and interactive Flickable under the finger that is wider
  inside than outside. It is found by its class name, as it has no public header.
- The innermost one gets the touch, as Qt Quick delivers it.
- The back swipe's strip still goes first, as in Flutter, where it lies over the page.

## Consequences

- A bar of tabs, a horizontal list and a `SwipeView` in a page follow the finger without a mark.
- A sideways drag over such a list no longer becomes a scroll of the page if the finger turns, also
  at the list's end. In Flutter it does not either.
- A Slider or a row that is swiped sideways still needs `pressAtOnce`: nothing tells that such an
  item has a horizontal gesture.
- A `PathView` is no Flickable and is not found.
- At each press that could reach something in the content, the scroller looks through the items
  under the finger once more.
