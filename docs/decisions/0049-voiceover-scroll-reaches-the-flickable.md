# 0049. VoiceOver's scroll gesture reaches the Flickable, for any app that asks

Status: accepted (2026-12-23)

## Context

VoiceOver scrolls with a swipe of three fingers. It asks the element under its cursor with
`accessibilityScroll:` and, where that answers no, the views above it; after a scroll it
expects `UIAccessibilityPageScrolledNotification` with the new place, and takes the same
place told twice, or no for an answer, as an end, for which it makes a sound
(`UIAccessibility.h`, `UIAccessibilityConstants.h`).

Qt's iOS plugin gives every accessible item an element of one class,
`QMacAccessibilityElement`, whose `accessibilityScroll:` runs the scroll action of that
element's own interface and answers yes whenever the element has an action interface
(Qt 6.11, `src/plugins/platforms/ios/quiaccessibilityelement.mm`). Every item of Qt Quick
has one. So in a list of a Qt Quick app the row, label or button under the cursor takes the
gesture, nothing moves, and VoiceOver is told that it scrolled: no speech, no sound. An
accessibility audit of an app found exactly that in every list, on a page, in a `GlassBox`
and in a `Sheet`.

This project had an answer already, for one case: `AppShell` with native bars replaced the
method while its bars were shown (`src/shell/shellaccessibility_ios.mm`), together with two
other fixes that belong to the bars. An app without native bars got none of it, and the
replacement dropped Qt's own method for good.

Options for an app without the shell:

1. **Handlers in the app**: `Accessible.onScrollDownAction` and its siblings on every item
   VoiceOver can stand on in a list. About eight row components in the app that asked, and
   every new one again. Qt would still answer yes for an element without a handler.
2. **Walk the accessible interfaces** from the element to the first one that offers the
   scroll action, and have this project's scroller attach the actions to the lists it
   drives. An item of Qt Quick offers a scroll action only where a handler was written
   for it (`QAccessibleQuickItem::actionNames()` adds those of the attached `Accessible`),
   a `Flickable` has none of its own, and a `PlatformScroller` has no call that scrolls its
   list by code: this needs handlers on every list after all, by the app or by a new part
   of the scroller, and leaves out every `Flickable` the scroller does not drive.
3. **Walk the items** from the element's item to the nearest `Flickable` that can still
   move and set its `contentY`, as the shell's fix did. Needs nothing from a list or an app
   but the switch.

## Decision

Option 3, in `NativeExtras.Core`, as a switch an app sets:
`NativeExtras::setAccessibleScrollEnabled(true)` (`accessiblescroll.h`). Core, because the
fix belongs to no feature of another module (a list on a page, in a box and in a sheet all
get it), because Core is where the other switches of the process live, and because the shell
already links it. Off by default, as every switch here.

- **What is replaced.** `accessibilityScroll:` on `QMacAccessibilityElement`, once, by
  `method_setImplementation`. Qt's own method is kept and called while neither the app's
  switch nor a shell with native bars asks for ours: with the switch off nothing changes.
- **What it leans on, none of it public Qt API:** the class's name; its property `axid`,
  the id that the public `QAccessible::accessibleInterface()` takes; and, to have the
  elements made anew after a scroll, the view's `clearAccessibleCache`, which
  [0047](0047-hosted-content-in-a-glass-box.md) already leans on. The guards are in one
  file of Core, `accessibleplugin_ios.mm`, which Dialogs uses too (Dialogs depends on Core
  for it), and are tested on a Mac with classes made for the test
  (`tests/auto/accessibleplugintest.mm`). Before anything is replaced the class is looked
  up by name, and it must implement the method itself, in UIKit's shape (a direction, a
  `BOOL`), and have the getter itself, giving an unsigned id: a method the class only
  inherits would be replaced for every object of the class above, and those have no
  `axid`. An object that is asked for its `axid` is asked first whether it has one. The
  cache call is made only where the view has it in the shape Qt 6.11 has. Where something
  differs nothing is replaced, a warning says so once, and VoiceOver works as Qt alone
  provides.
- **The walk.** From the element's interface up `parent()` to the first interface whose
  object is an item (public API), then up `parentItem()`, the item itself counted. The
  nearest item that answers gets the gesture: one for which the app wrote a handler for
  that direction (`Accessible.onScrollDownAction` and its siblings; Qt Quick lists a
  scroll action among an item's actions only then), or a `Flickable` with content beyond
  its edge in the asked direction. The app's handler is run as Qt's own method runs the
  element's, with Qt's answer, yes; what VoiceOver is told after it is the app's to say.
  A list at its end hands the gesture to what lies around it. Nothing: the answer is no,
  VoiceOver asks the views above, finds nothing and makes its sound.
- **Which Flickables.** One that is not `interactive` is scrolled: it is moved by
  something else than Qt's own drag, a `PlatformScroller` or the app, and the gesture is
  one more such thing. One that is disabled is not.
- **The direction.** `UIAccessibilityScrollDirectionDown` brings into view what lies
  below, `Up` what lies above; `Next` and `Previous` go the same ways. The evidence:
  Apple's reference says of `down` "The user is scrolling down" (`UIAccessibility.h` has no
  comment per value); Qt's plugin maps `Down` to its scroll-down action; Flutter's engine
  maps `Down` to the scroll that reveals what is below and says in a comment that for up
  and down UIKit names the way the scroll bar goes. A `UIScrollView` could not be asked
  on a device: without an assistive technology running it answers no to every direction
  and does not move, and turning one on is a setting of the system. **The shell's fix had
  them the other way round** (`Up` and `Next` went further down the list). That is
  corrected with this: an app with native bars scrolls the other way from now on for a
  swipe up or down. It was never confirmed with VoiceOver either way; the hand test is in
  `tests/manual/shell.md`. Sideways only a handler of the app answers; without one the
  answer is no: nothing here pages sideways by the gesture.
- **The page.** What shows of the `Flickable`: its rectangle less its `topMargin` and
  `bottomMargin`, which is where an app's own bars lie over a list, and between a shell's
  native bars where those cover it. Set at once, without a motion: a `PlatformScroller`
  that is idle takes a `contentY` it did not write as the app's move, and nothing is
  written back. Where the margins are plain padding and no bar lies there, the page is
  that much shorter and a row more is repeated; the shell's fix for a focused row uses
  the same band and brings a row clear of the padding, which costs nothing. In a view
  with rows the row cut off at the lower edge becomes the first one shown, back the row
  cut off at the upper edge the last; a row taller than the page is paged through by the
  page (an edge is "cut off" only beyond half a point, so that a row whose edge lies a
  rounding error off the page's does not give a step of nothing and with it VoiceOver's
  sound for an end in mid-content); content without rows moves by nine tenths of what
  shows. A row is what a `ListView` or a `GridView` shows for an index now, asked of the
  view (`indexAt()`, `itemAtIndex()`), so that a delegate needs no `index` of its own and
  one that a view with `reuseItems` keeps for later, at its old place, does not count; in
  a plain `Flickable` it is an item of the content with a whole-numbered `index` (a
  `Repeater`'s). The page and the rows are measured in the `Flickable`'s own points, the
  measure `contentY` has: the content of a window may be shown smaller than it is (a
  native sheet that floats shows it at 0.96), and a step measured in the window fell
  short by as much. Never beyond the content's range, margins included.
- **What VoiceOver is told**, 0.15 s after the scroll and again each 0.15 s while the
  content still moves (an app's `Behavior` on `contentY` animates the page; at most 12
  times): first the content is put back into its range where it lies beyond it (a
  `ListView` estimates its height from the rows it has made, and a position written from
  outside is not put back by the view), the rows of the new page are put right for
  assistive technology ([0050](0050-an-item-views-rows-for-assistive-technology.md)) and
  the elements made anew. Then: the layout changed, with the topmost element that lies
  whole in the page for VoiceOver's cursor, a row's own or one inside a row, and only
  where the page shows no such element the topmost one of any item in the `Flickable` (a
  paragraph; a header over the list or a named scroll bar would win over the first row
  otherwise); and the page scrolled, with the place in words. What is written on the way
  runs the app's handlers, so the `Flickable` is looked at again after each write.
- **The place in words** is the first of three that differs from what VoiceOver was told
  last: "Rows 9 to 16 of 400" for a view with a `count` and rows shown whole, "Page 2 of
  5", "40 percent". `UIAccessibilityConstants.h` says that the same status told again is
  taken for a border, and no single wording differs after every move in every kind of
  view: a page counted in whole bands repeats when a step is row-aligned or short, rows
  repeat where no row shows whole. The texts are translated in the context
  `NativeExtras::AccessibleScroll`; while only the shell paged it was
  `NativeExtras::AppShell`, so an app that translated them has to move them.
- **A yes that is followed by nothing** does not happen silently: where the `Flickable`
  is gone by the time VoiceOver is to be told (its page was closed), VoiceOver is told
  that the layout changed, without an element; where the content is back where it was
  (something wrote it back), the place is told as it is, which is the same text as before
  and so VoiceOver's sign for an end.
- **A Qt that does this itself.** `accessiblescroll_ios.mm` has a constant for the first
  such version; none is known, Qt 6.11 does not. From that version on nothing is replaced:
  ours would run first and page by another rule than Qt's.
- **The shell** keeps its other two fixes (the order of a list's rows, a focused row
  behind a bar) and asks Core for this one while its native bars are shown, with the part
  of a list that shows between the bars as the page.

## Consequences

- An app gets the gesture in every `Flickable` with one line and no code at its lists. A
  `Flickable` cannot be left out of it.
- A rename in Qt's plugin turns the fix off, with a warning; nothing breaks. The names are
  checked against each new Qt version, with the two other places that lean on the plugin
  (0047's cache call, the text responders of the keys after a container).
- The scroll is a jump, not the list's motion: VoiceOver's own page scroll of a system
  list is animated, ours is not.
- While the switch is on, an app's own scroll handler runs only on the nearest item
  around the element that has one, before any `Flickable` nearer to the element; under Qt
  alone it runs only on the element itself.
- The rule (which `Flickable`, how far, what is told) is tested on a desktop
  (`tests/auto/accessiblescrolltest.cpp`), the guards on Qt's plugin too
  (`tests/auto/accessibleplugintest.mm`). That the gesture arrives was run on an iPhone 15
  Pro Max with iOS 27.2 by calling `accessibilityScroll:` on elements from inside a test
  build of an app: on a row of a list on a page (12 rows of 72 under a margin of 48: to
  the end in one page, no at the end, back, no at the beginning), on a row of a table in
  a `Sheet` (a plain `Flickable`: the same) and on a row of a picker in a `GlassBox`
  (2220 rows without delegates: twelve pages of 267.3 down and back); the elements'
  frames moved with the content; a swipe sideways answered no; with the switch off Qt's
  own answer came back (yes, nothing moved). After the rework for a review's findings,
  again on a page: the list of 12 rows as before, and a list of 45 rows in three pages
  (464 to 1047 to 1623 and back to 1038), each page beginning with the row that was cut
  off, and the rows of each page among the elements afterwards. VoiceOver itself, with
  three real fingers, the spoken place and the sound at an end are a hand test
  (`tests/manual/shell.md`).
- **Rows that come into view** were found missing from the elements after a scroll in
  that app's list. That is a fault of Qt Quick's item views and has its own record and
  switch: [0050](0050-an-item-views-rows-for-assistive-technology.md). The scroll puts the
  rows of the list it moved right itself before it sends VoiceOver's cursor to one.
- Not decided by a device, because VoiceOver was not running: whether its cursor, left on
  a row that scrolled out because no element lay whole in the new page, makes the shell's
  fix for a focused row scroll the list back.
