# 0035. Pages that lie side by side have a scroller of their own

Status: accepted (2026-12-13)

## Context

An app has tabs whose pages are turned with a finger, as Flutter's `TabBarView`. Each page is a
vertical list with a `PlatformScroller`. With Qt's own means, a horizontal `ListView` with
`snapMode` or a `SwipeView` around such lists, no swipe turned a page: the scroller holds the
press, and at 18 lp of travel in any direction its drag was the last one left in the arena.

In Flutter the pages and the list have a drag recognizer each in one arena. The pages win at 18 lp
sideways, the list at 18 lp up or down, and the list wins a tie because it lies deeper.

Options:

1. Let the list give up when the finger goes sideways, and leave the rest to Qt's `ListView`.
   Its flick, its threshold and its snapping are not Flutter's, and it does not follow a trackpad.
2. Give `PlatformScroller` a horizontal direction. Most of it (the bounce, the stretch, taps, held
   presses, rows that change their height) has no use for pages, and each part would need both axes.
3. A type of its own for pages, that shares the physics and takes part in the same arena.

## Decision

Option 3: `PageScroller` in `NativeExtras.Physics`.

- It lies around the pages, not over them, and sees the touches of everything in them
  (`childMouseEventFilter`), as `PageNavigator` does for its edge strip. Which item a press reaches
  is left to Qt Quick.
- A `PlatformScroller` looks for a `PageScroller` around it at a press, and no longer wins as the
  last one left there. On a trackpad, too, its drag then waits for 18 lp.
- The pages stop at the first and the last one on every platform, as in Flutter, where the
  `TabBarView` asks for this itself.
- The bar of tabs is the app's. It has `page`, with the part between two pages, and `goTo()`.

## Consequences

- A vertical list, a list that scrolls sideways, a `Slider` and the back swipe each get their
  finger in a page, with the rules of Flutter's arena.
- On Android, Flutter stretches the pages when they are pulled beyond the first or the last one.
  That is not ported.
- The pages go from left to right. A mirrored `ListView` (right to left) is not supported.
- A mouse wheel does not turn pages. Neither does a trackpad on Windows and Linux, where Qt does
  not report when the fingers touch and lift.
