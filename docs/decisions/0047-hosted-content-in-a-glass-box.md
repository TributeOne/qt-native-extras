# 0047. A form of the app stands in a native container: the glass box

Status: accepted (2026-12-23); amended by
[0048](0048-a-sheet-of-the-system-for-an-item-of-the-app.md) (the accessibility elements
of a hosted window are built anew when its item changes)

## Context

[0037](0037-alerts-of-our-own.md) gave questions with a few buttons to the system's alert and
left forms with the app: "the systems have no alert for them". A form has what no alert
holds: a line for what went wrong, a button that is off while a call runs, a choice among
three. Where a person chose the system's look, the forms of the first app were the only
dialogs left in the app's own style, in a box the app drew.

[0002](0002-native-components-over-qt-content.md) sets the rule for such a gap: the
system's own component, never an imitation of it. There the system's component lies above
Qt's content. A form needs it the other way round: the system's material below, Qt's content
on it.

Measured on an iPhone 15 Pro Max with iOS 27.2, with Qt 6.11:

1. Where Qt's view lies decides what assistive technology is told. Qt's iOS plugin takes a
   window's geometry from its view's frame in the superview, and a foreign window's geometry
   is its view's frame when the QWindow is made. With Qt's view inside a host view that is
   the box, every rectangle Qt reports is relative to the box: off by the box's origin for
   all elements.
2. The keyboard's inset ([0026](0026-keyboard-as-an-inset.md)) was computed for whatever
   window had the focus, so the pages of the window behind moved up for the keyboard of a
   field in the box.
3. A Qt Quick Controls item leaves a header that does not show out of its implicit height.
   An item asks for more once it lies in the box's window; a window size that was set
   before the window's size was connected to the item's left the item 45 points too low
   at every opening but the first.
4. A constraint of priority 999 for the box's height moves UIKit's keyboard layout guide
   instead of giving way: a form higher than its room stood under the keyboard.
5. A view controller presented right after a dismissal without animation has no presenter
   when the call returns; UIKit shows it a moment later.

Options for the content: a copy of the form made for the box (a second set of bindings to
keep alike), or the app's own item moved into the box for the time it is open.

## Decision

`NativeExtras.Dialogs` has `GlassBox`: a box in the middle of the screen that shows an
existing item of the app (`contentItem`), moved into the box while it is open and given back
afterwards. 0037 stays: alerts are alerts and get no fields. Forms now have a native
container while their content stays the app's. It applies 0002's rule with the stacking the
other way: Qt's view lies over the system's glass.

- **Two halves.** The hosting core (`HostedContent`) takes the item, keeps it at the size of
  what it lies in, tells how high it asks to be, moves the keyboard focus in and back, and
  gives the item back: to its former parent, before the same sibling, with its place, its
  size, the bindings on them and the `focus` it had. For a native container it puts the item
  into a transparent Qt Quick window of its own and makes that a child window of a view of
  the container. It knows nothing of the container. The container is the backend: on iOS a
  view controller with a dim, the glass, the constraints and the transition. A sheet can be
  another container on the same core.
- **One rule for the size.** The item has the size of what it lies in, connected before the
  first size is given. How high the item asks to be goes the other way, to the container,
  which sets the height. Before the container reads that height the core lays the item out:
  `QQuickItem::ensurePolished()` over the item's tree, repeated while the height still moves,
  at most three times. A layout that is polished a frame later would make the box take two
  or three heights at an opening.
- **Where Qt's view lies.** The foreign window is the presented controller's view, which
  covers the screen from (0, 0). Qt's view is its direct subview, held on the glass by
  constraints: a sibling over the glass, not inside the glass's `contentView`. Its frame is
  then its place on the screen, and what Qt reports to assistive technology is right. A
  move without a new size does not reach Qt's view, so the container's layout asks it to
  report again.
- **A second Qt layer.** The item's window is a second layer of Qt's with an alpha channel.
  [0029](0029-composed-layers-after-an-activation.md) and
  [0031](0031-composed-layers-with-the-keyboard.md) make Qt's layers not opaque for a while
  and opaque again; they leave a layer with an alpha channel alone, so this one stays not
  opaque.
- **The box.** `UIGlassEffect` in a `UIVisualEffectView`, iOS 26 or later; below that, and on
  every other system, `nativeAvailable` is false. Width 320, the width of a
  `UIAlertController`'s view (UIKit has no public value; measured), at most the window's
  width less 2 x 16. Height from the content, at most the room between the upper safe area
  and the keyboard, 16 from each. In the middle of that room by UIKit's
  `keyboardLayoutGuide`, so the system moves it with the keyboard. The height the content
  asks for is a constraint of low priority (finding 4). Corner radius 34, as the alert's
  view. A dim of black at 20 %, and a fade with a slight scale like an alert's; these are
  ours, set by eye, since UIKit has no public alert container for a view of an app.
- **Closing takes what lies over the box.** The box is dismissed through its presenter, so
  an alert presented over it goes with it; such an alert ends as one without a button
  (`finished(-1)`).
- **The keyboard's inset.** This record changes one point of
  [0026](0026-keyboard-as-an-inset.md): for which window the inset counts. It counts only
  for a window of the app's own. It is 0 while a window in a native container has the
  keyboard, and while a view of the system has it. Whose keyboard it is is asked of UIKit's
  first responder, at every keyboard notification and at every change of Qt's focus window,
  in both directions: Qt hears of a new focus window later than UIKit posts its
  notifications. A hosted window says that it is one (a dynamic property); a child of a
  foreign window alone is none, since an app's main Qt window may lie in a native UI.
- **Backends** as `Alert` has them: `backend` (Automatic, Native, QtQuick), `activeBackend`,
  `nativeAvailable`. Unlike an alert, Automatic does not fall back: where the system has no
  glass, `open()` shows nothing and the app shows its own dialog, which it has anyway. The
  Qt Quick backend is there on request: a `Pane` of Qt Quick Controls in the window's
  overlay, of the same width, with the same signals and the same hosting core. It is not a
  glass imitation (0002): it lets an app's tests run the path of the native box on a
  desktop.
- **The glass's look** is `colorScheme`, of Qt's own `Qt::ColorScheme`: the system's
  appearance unless the app says Light or Dark for an item that brings its own colors.
- **Nothing closes a box but the app and a press beside it.** A box whose item or window is
  deleted, or whose presenter the system dismisses, cannot stay: that is told as a dismissal
  of its own (`Withdrawn`). One item is in one box at a time.

## Consequences

- One more window per open box on iOS: a Qt Quick window with its own scene graph and render
  thread, made at `open()` and deleted after the box has gone.
- The item must cope with a fixed width of 320 and scroll when it gets less height than it
  asks for. Its `x`, `y`, `width` and `height` are the box's while it is open.
- In the native box the item lies in another window. What it took from the window it came
  from or from its parents there does not come along: the font, palette and locale that Qt
  Quick Controls pass from parent to child, a style's attached properties set on the window
  or on a parent, `Window.window`, the window's overlay. What is set on the item itself, or
  bound from the app's objects, stays.
- The native box exists on iOS 26 and later only. Apps keep their own dialog for everything
  else, or ask for the Qt Quick backend.
- Pages no longer get an inset for a keyboard that is not theirs. The search field of a
  native `AppShell` is such a keyboard; its height is in `AppShell.bottomInset`.
- Tested automatically: the interface against a recording backend, the Qt Quick backend in a
  window, the hosting core with a window of its own (the size at every hosting, the give
  back, the focus), the keyboard's rule as a table and with a stand-in input context. On a
  device, with touches injected inside Qt: the box's geometry over repeated openings, the
  keyboard, the rectangles told to assistive technology. By hand, open: a finger, the
  system's keys, VoiceOver, rotation (`tests/manual/dialogs.md`). An iPad was not tried.
- When accessibility is first switched on with a box open, Qt's iOS plugin logs about a
  dozen "Could not create a11y element" lines (an interface without a window); none at
  later openings and closings. The cause was not followed into Qt.
