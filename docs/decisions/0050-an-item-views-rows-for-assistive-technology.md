# 0050. An item view's rows are put right for assistive technology, for any app that asks

Status: accepted (2026-12-23)

## Context

[0049](0049-voiceover-scroll-reaches-the-flickable.md) left one point open: after a scroll
the rows that had come into view were not among the elements VoiceOver gets. That is a
fault of Qt Quick's item views, on every platform, and no scroll gesture is needed for it.

Whether an item is told to assistive technology is one flag of the item
(`QQuickItemPrivate::isAccessible`), the one `Accessible.ignored` writes; an accessible
parent lists the children that have it (`qaccessiblequickitem.cpp`, `unignoredChildren()`).
A `ListView` and a `GridView` write that flag on the root of each delegate themselves, in
`QQuickItemViewFxItem::setVisible()` (qtdeclarative 6.11, `qquickitemviewfxitem.cpp`):
culled and not told, or neither. They call it from their layout pass
(`QQuickListViewPrivate::layoutVisibleItems()`, `QQuickGridViewPrivate`'s) and for a
delegate that goes into the pool of a view with `reuseItems`. A layout pass runs when the
model or the view's size changes. A scroll does not run one: `viewportMoved()` culls and
unculls the delegates directly and leaves the flag alone, and so does the filling of the
`cacheBuffer`. The flag was added to `setVisible()` for QTBUG-100866, so that culled
delegates are not told.

What follows, each shown in `tests/auto/accessiblerowstest.cpp` on Qt 6.11.3:

- After a layout pass, the rows that were in the viewport are told and the rows that
  existed outside it (the `cacheBuffer`'s, or every row of a short list) are not, and that
  stays so wherever the view is scrolled to: the rows in view are missing, rows out of view
  are told.
- A view with `reuseItems` loses its rows one by one: a delegate that went into the pool is
  not told when it is used again. Down a page, up, and down again: none of the rows in
  view is told.
- `GridView` the same.
- `Accessible.ignored` on a delegate's root does not hold: the next layout pass writes
  the viewport's answer over it. A binding stays in place and writes again when its value
  is evaluated again. A bare `Text` as a delegate's root has no flag of its own and is told
  only where a layout pass found it in view.
- An element one level below the delegate's root is never touched by the view.

On an iPhone it was measured in an app's list of 12 rows of which 9 show: the last three
were never among the elements Qt gives UIKit, wherever the list stood and whoever had moved
it.

Options:

1. **Make the view run a layout pass** after it has moved: no public call does it without
   a change (`forceLayout()` returns without pending changes); a property of the app's
   list would have to be written and written back (a display margin, the size), and a
   layout pass runs Qt's fixup of the position, which a `PlatformScroller` in mid-scroll
   has to defend against.
2. **Write the flag where Qt forgot to**, by Qt's own rule, through the attached
   `Accessible` object's `ignored`.
3. **Write `QQuickItemPrivate::isAccessible`** through Qt Quick's private headers: Core
   would compile against them for one bit.

## Decision

Option 2, in `NativeExtras.Core`, as a switch of its own:
`NativeExtras::setAccessibleRowsEnabled(true)` (`accessiblerows.h`). Its own switch, beside
[0049](0049-voiceover-scroll-reaches-the-flickable.md)'s, because it is another thing: it
is for every platform and every assistive technology (a UI test that reads the accessible
tree too), it replaces nothing of a plugin, and it will go at another Qt version. Off by
default, as every switch here.

- **The rule is Qt's own**, applied where Qt does not apply it: a delegate is told when it
  lies in the viewport, the display margins counted and an edge that touches counted too
  (`endPosition() >= from && position() <= to`). For a `GridView` it is the cell that
  counts, as in Qt (`rowPos() + rowSize()`), for a `ListView` the delegate's own extent.
  One difference is left at the very edge: Qt counts a `ListView` row from its section
  header where it has one, and the header's item is not to be had through public API, so
  a row whose header alone reaches into the viewport is told by Qt's pass and not by this
  one. The layout directions are read by their enumerators' names: the views' numbers are
  their own (`BottomToTop` is 3). A row that has left the viewport is not
  told, which is what the commit for QTBUG-100866 set out to do.
- **What is written.** `ignored` of the delegate root's attached `Accessible` object,
  through the meta object (`QObject::setProperty`). That leaves a binding of the app in
  place, as the view's own write does, and Qt tells the platform itself that an element
  came or went. Only a root that already has the attached object (Accessible properties in
  QML, or a control of Qt Quick Controls, which makes it when assistive technology is in
  use) is written: making the object would make an element of an item that was none.
- **What it cannot know** is whether a root's flag is off by Qt's fault or by the app's
  wish: it is one bit, and Qt writes over the app's wish at every layout pass anyway. So on
  a delegate's root the viewport decides, as after a layout pass of Qt's. An app that
  wants a row left out, or told by a stand-in, gives the root no Accessible properties and
  puts the element one level below it.
- **Which items.** The rows the view shows now, by the view's own account: a child of
  its content item for which `indexAt()` at the item's middle gives an index and
  `itemAtIndex()` of that index gives the item back. That needs nothing of a delegate (no
  `index` property; the app that asked declares none) and leaves out by itself the
  header, the footer, the highlight, a section, anything the app put into the content,
  and a delegate that waits in the pool at its old place, which Qt has already put right
  when it let it go. The current item, which a view keeps when it has let its row go, is
  not told while it is no row and lies outside the viewport. A delegate without a size
  is no row to `indexAt()` and is left as it is.
- **When.** While the switch is on and assistive technology is in use
  (`QAccessible::isActive()`, followed with an activation observer), an event filter of
  the application takes up every `QQuickWindow` when it is exposed and follows its frames.
  A tenth of a second after a frame the visible items of that window are walked, and every
  item view found is put right. Whatever moves a view or lays it out draws a frame: a
  finger, a fling, a `PlatformScroller`, a written `contentY`, a model change, VoiceOver's
  scroll of 0049. No list is registered and nothing is kept per list. While no assistive
  technology is in use there is no filter, no connection and no timer.
- **The elements on iOS.** Qt's plugin forgets the elements of top-level windows when a
  flag changes, not a child window's (the window of a `GlassBox` or a `Sheet`). So after
  the rows of any window changed, that window's view is asked to forget its elements,
  through `clearAccessibleCache` as in [0047](0047-hosted-content-in-a-glass-box.md); for
  a top-level window that is once more than needed.
- **A window's frames come from the render thread**, so the word of one arrives later,
  also after the window has gone or the switch went off: the window is held by a guarded
  pointer and such a word is dropped.
- **VoiceOver's scroll** (0049) puts the rows of the list it moved right before it looks
  for the element its cursor goes to, whether or not this switch is on.
- **What it leans on**, none of it public C++ types of Qt: the class names
  `QQuickItemView` and `QQuickAccessibleAttached`, read from meta objects as
  `QQuickFlickable` is elsewhere in this project; that an attached object is a child of
  what it is attached to, and has a property `ignored`; the views' documented properties
  `contentItem`, `currentItem`, the display margins, the cell size, the orientation or
  flow and the layout directions; and their methods `indexAt()` and `itemAtIndex()`.
  Those two are documented, but `indexAt()` is said to give -1 "outside the visible
  area", while this needs it to answer for the rows a view keeps ready in its cache
  buffer, as the code of Qt 6.11 does (it asks every item the view has made): that is
  leaning on the implementation, and the tests that scroll a buffered list fail when it
  changes. `QAccessible::installActivationObserver()`, `ActivationObserver` and
  `setActive()` are in Qt's public header and not in its documentation. Where a class
  name or the property is gone nothing is found and nothing is written (a property that
  is not there is not made). The code needs a Qt built with accessibility.
- **Not covered:** Qt Quick content in a `QQuickWidget` or under a `QQuickRenderControl`,
  which have no `QQuickWindow` whose frames could be followed.

## Consequences

- An app gets its rows back with one line. A view's delegate whose root has Accessible
  properties needs nothing else.
- On a delegate's root the app's own `Accessible.ignored` loses against the viewport more
  often than under Qt alone: after every frame instead of after every layout pass. A row
  that a style tells through a stand-in below an ignored root is told twice while it is in
  view, as it already is after any layout pass of Qt's.
- Each flag that changes makes Qt send its event for an element that came or went; on iOS
  Qt's plugin answers each with a layout-changed notification. A view that is scrolled
  sends them at most ten times a second, for the rows that crossed the viewport's edge.
- A bare `Text` or any other root without Accessible properties is left as Qt leaves it.
  `TableView` and `PathView` are no item views and are not looked at.
- **When it can go.** When Qt writes the flag wherever it culls a delegate (the fix asked
  for in the bug report), the first four test functions of
  `tests/auto/accessiblerowstest.cpp`, which show the fault, fail on that Qt version. Then
  the switch gets a version gate as 0049's has, does nothing from that version on, and is
  removed when the oldest supported Qt has the fix.
- **Reading on with a swipe.** VoiceOver's swipe to the next element ends at the last
  row that touches the viewport; rows further down are reached after a scroll. Under Qt
  alone the rows of the cache buffer were sometimes told, by accident, and VoiceOver's
  cursor could go to a row that was not on the screen. An `AppShell` with native bars
  scrolls a focused row into view, after which the next row is told; an app without the
  shell has VoiceOver's scroll of 0049 for it. Whether such an app should get the
  shell's fix for a focused row as well is open.
- The rule and the switch are tested on a desktop. On an iPhone 15 Pro Max with iOS 27.2
  it was run in a test build of an app, by reading the elements Qt gives UIKit against
  the rows' places: a list of 12 rows of which 9 show and a list of 45 rows, after a
  written `contentY`, after a finger's drag (touches handed to Qt's view) and after
  VoiceOver's scroll: with the switch off the rows that came into view were missing each
  time (told 1 to 9, in view 4 to 12; told 1 to 10, in view 19 to 29), with it on the rows
  told were the rows in view each time, at their places. Not run: VoiceOver itself, a
  fling, a list in the window of a `GlassBox` or a `Sheet`, Android and the desktops'
  screen readers.
