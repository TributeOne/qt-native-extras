# Alerts, the glass box and the sheet (`NativeExtras.Dialogs`)

`Alert` asks a question or tells something, with a few buttons, as a dialog or as an action
sheet. It is shown by the system or by Qt Quick Controls in the app's style
([decision 0037](decisions/0037-alerts-of-our-own.md)).

`GlassBox` shows an item of the app, a form say, in a box in the middle of the screen: of the
system's glass on iOS 26 or later
([decision 0047](decisions/0047-hosted-content-in-a-glass-box.md)). See
[GlassBox](#glassbox) below.

`Sheet` shows an item of the app in a sheet from the lower edge of the screen: the system's
sheet on iOS 26 or later
([decision 0048](decisions/0048-a-sheet-of-the-system-for-an-item-of-the-app.md)). See
[Sheet](#sheet) below.

## Alert

Status: new. The interface and the Qt Quick backend are covered by an automated test
(`tests/auto/alerttest.cpp`). The system's alerts build and link; they have not been run by
hand yet (`tests/manual/dialogs.md`).

### Interface

```qml
import NativeExtras.Dialogs

Button {
    text: qsTr("Delete")
    onClicked: question.open()

    Alert {
        id: question

        title: qsTr("Delete the track?")
        message: qsTr("It is removed from this device.")

        AlertButton { text: qsTr("Cancel"); role: AlertButton.Cancel }
        AlertButton {
            text: qsTr("Delete")
            role: AlertButton.Destructive
            onClicked: track.remove()
        }
    }
}
```

| Type | Properties, methods, signals |
|---|---|
| `Alert` | `title`, `message`. `style`: `Alert.Dialog` (default) or `Alert.ActionSheet`. `buttons` (default property): list of `AlertButton`, in the app's order. `backend`: `Alert.Automatic` (default), `Native`, `QtQuick`. `activeBackend` (read-only): what the next `open()` uses, `Native` or `QtQuick`. `nativeAvailable` (read-only). `opened` (read-only). `open()`, `close()`. Signal `finished(index)`: the index of the chosen button in `buttons`, -1 for none |
| `AlertButton` | `text`. `role`: `AlertButton.Default` (default), `Cancel`, `Destructive`. Signal `clicked()`, before the alert's `finished` |

- The alert shows what it holds at `open()`. A change while it is open, also of `backend`,
  counts from the next opening. `open()` while it is open does nothing; an alert without
  buttons is not shown (with a warning).
- `close()` closes it without a button: `finished(-1)`, no `clicked()`. Deleting an open
  alert closes it without a signal.
- An alert has one Cancel button. A second one counts as Default. Escape (macOS, Qt Quick)
  and a tap beside an action sheet choose it. Without one, Escape closes a Qt Quick alert
  with -1.
- The alert belongs to its first ancestor that is an item in a window: it is shown in that
  item's window, and an action sheet on an iPad points at that item. Ancestors in no window
  are passed over, so an alert may be declared in the content of a popup that is closed, and
  in a `Page` of Qt Quick Controls: the Qt Quick backend makes its dialog with the alert's
  own QML engine and context.
- Forms, lists to choose from and anything with fields are not alerts: they stay with the
  app, which can show a form in a `GlassBox`.

### Backends

| | iOS | macOS | Qt Quick (everywhere) |
|---|---|---|---|
| Shown as | `UIAlertController`, presented by the view controller at the top of the window | `NSAlert` as a sheet of the window | `Dialog` of Qt Quick Controls in the window's overlay, modal, in the app's style |
| Dialog | an alert | an alert | in the middle; the buttons in a `DialogButtonBox`, ordered by the style |
| Action sheet | an action sheet from the bottom, Cancel apart; on an iPad a popover at the item | an alert | at the bottom; the buttons one under the other, Cancel last |
| Destructive | `UIAlertActionStyleDestructive` | `hasDestructiveAction` | `DialogButtonBox.DestructiveRole` |
| Keys | – | Return: the app's last button, but never a destructive one; Escape: Cancel | Escape: Cancel |

`Automatic` is Native on iOS and macOS. On every other system `nativeAvailable` is false and
every alert is shown by Qt Quick Controls.

On macOS the buttons go in as the Mac orders them: the app's last button rightmost, Cancel
last. NSAlert gives Return to the rightmost button and Escape only to a button titled
"Cancel" (NSAlert.h, `addButtonWithTitle:`); the backend gives Escape to the Cancel button
whatever its text and takes Return from a destructive one, so that a key alone never
destroys anything.

The backends implement one private C++ interface (`alertbackend_p.h`); a recording backend
in `tests/auto` tests the alert without showing anything.

## GlassBox

A form has fields, a line for what went wrong, buttons that are off while something runs:
no alert of a system holds that, and an app draws it itself. `GlassBox` gives such an item a
container of the system: a box of the system's glass in the middle of the screen, over a
dim, that the system moves with the keyboard. What is in the box stays the app's.

Status: new. The interface, the Qt Quick backend and the hosting of the item are covered by
an automated test (`tests/auto/glassboxtest.cpp`). The native box builds and links; it was
run on an iPhone 15 Pro Max with iOS 27.2 with touches and text injected inside Qt (its
geometry over repeated openings, the keyboard, the rectangles told to assistive
technology). Not run: a finger, the system's keys, VoiceOver, rotation, an iPad, and the
gallery's page on a device (`tests/manual/dialogs.md`).

### Interface

```qml
import NativeExtras.Dialogs

Item {
    // the form's place while the box is closed: nothing in it shows
    Item {
        visible: false

        Page {
            id: form
            background: null   // the box is the surface
            // a title, fields, buttons
        }
    }

    GlassBox {
        id: box

        contentItem: form
        dismissOnOutsidePress: false
        onOutsidePressed: if (!form.busy) box.close()
    }
}
```

| Member | |
|---|---|
| `contentItem` | The item to show. Read at `open()` |
| `backend` | `GlassBox.Automatic` (default), `Native`, `QtQuick`. Automatic is Native |
| `activeBackend` (read-only) | What the next `open()` uses: `QtQuick` if that is asked for, else `Native`, which shows a box only where `nativeAvailable` |
| `nativeAvailable` (read-only) | Whether the system has the glass: iOS 26 or later |
| `opened` (read-only) | From `open()` until `close()` or another dismissal |
| `dismissOnOutsidePress` | `true` (default): a press beside the box closes it. `false`: the press is only told |
| `colorScheme` | The look of the native glass, of Qt's `Qt.ColorScheme`: `Unknown` (default) is the system's appearance; `Light` and `Dark` are for an item that brings its own colors whatever the system's appearance is. Read at `open()` |
| `open()` | Shows the box with the item in it and gives the item the keyboard focus |
| `close()` | Closes it |
| `outsidePressed()` | A press beside the box, on the dim; also VoiceOver's escape gesture |
| `dismissed(reason)` | The box is no longer open, after `openedChanged`: `GlassBox.Closed` (by `close()`), `OutsidePress`, or `Withdrawn` |
| `closed()` | The box has gone from the screen and the item is back |

- While the box is open the item lies in the box and has the box's size. The box is 320
  wide, the width of the system's alerts, whatever the item asks for (less only where the
  window is narrower than 352), and the item is laid out in that width. The box is as high
  as the item then asks to be (`implicitHeight`) and follows when that changes: a line that
  appears under a field makes the box grow. It never gets more than its room: an item that
  gets less height than it asks for has to scroll, so a form's content belongs in a
  `Flickable`.
- When the box has closed, the item is back where it was: at its former parent item (or at
  none), before the same sibling, with its former place and size, with the bindings its
  `x`, `y`, `width` and `height` had, and with the `focus` it had. If the sibling is gone
  or lies elsewhere by then, the item is its parent's last; an item the app moved elsewhere
  while the box was open stays where the app put it. The box does not change the item's
  `visible`: an item that shows nowhere else stands in a hidden parent, as above. A Qt
  Quick Controls item leaves out of its implicit height what does not show (a `Page`'s
  header and footer): the box takes the height the item asks for once it shows.
- Anchors are not handled. An item that is anchored, or that a layout or a positioner
  places, is not for a box: its anchors point at items of another parent while it is in
  the box (Qt Quick warns and ignores them), and its neighbours move up while it is away.
  Put such an item into a plain `Item` and give that to the box.
- `open()` gives the item the keyboard focus. In the native box it arrives when the box
  has appeared, a moment after `open()` returned; until then the app's window has it. A
  field that should have the keys says so by `focus: true` (the item should be a focus
  scope, as a `Page` or a `FocusScope` is), or gets `forceActiveFocus()` at any time: it
  has the keys as soon as the box has them. When the box closes, the focus is back with
  the window below and the item that had it there, unless it went elsewhere meanwhile.
- `open()` does nothing while the box is open. Without an item, with an item that is in
  another container (one item is in one container at a time, a `GlassBox` or a `Sheet`,
  also while that one is on its way out), without a
  window to show it over and where the backend has no box, it warns and `opened` stays
  false: check `opened` after `open()` and show the app's own dialog otherwise.
- `close()` and a press beside the box (with `dismissOnOutsidePress`) tell
  `dismissed(reason)` at once; `closed()` follows when the box has gone, a moment later.
  An `open()` in between, or from a handler of `dismissed`, takes the closing box away at
  once, without its `closed()`, and opens a new one (if the new one cannot be shown,
  `closed()` comes for the one that went); from a handler of `openedChanged` it tells no
  `dismissed()` either. A `close()` from a handler of `outsidePressed` is one dismissal,
  `Closed`.
- Nothing else closes a box, with one exception: it cannot stay when its item or the
  window it is shown over is deleted, or when the system dismisses what presented it. Then
  it is told as `dismissed(GlassBox.Withdrawn)` and `closed()`. A box over a `Sheet` or
  over another box goes with the one below it, in the same way. Deleting an open box takes
  it away at once, gives the item back and tells nothing; a box may be deleted from any of
  its handlers.
- A native box that closes takes with it what is presented over it. An `Alert` shown over
  a box ends then as one closed without a button: `finished(-1)`.
- The box belongs to the window of its first ancestor that is an item in a window; it may
  be declared in its own item, in a popup that is closed, or in a `Page` of Qt Quick
  Controls (whose content item, made in C++, is then its parent). The Qt Quick backend makes
  its pane with the box's own QML engine and context, so the box itself has to come from
  QML, or else its anchor.
- A box over another container (a box opened from a form that is itself in a box, a box
  over a `Sheet`) gives the keyboard focus back to the window of the container below when
  it closes, if that is still there and shows; else to the app's window.
- The keyboard after a container has gone (iOS, both native containers and the native
  `Alert`). UIKit puts back
  the first responder of the moment a view controller was presented when that controller
  is dismissed. Where a field below had the keyboard, that responder is a text responder of
  Qt's iOS plugin, and Qt has replaced it since: the plugin makes a new one when the keys go
  to a field in the container and again when they come back, and it only ever resigns the
  one it uses now. Left alone, the keyboard of the old responder stays up for good once the
  field below loses the focus. So, once a container has left the screen, a text responder
  of Qt that is the first responder is handed back to Qt where Qt's focus object takes
  text (Qt then makes its own responder the first one), and resigned where nothing takes
  text; any other first responder is left alone (`keysaftercontainer_p.h`). Qt's
  responders are told by the class name prefix of the plugin's classes (`QIOSText`), which
  is no public Qt API: where a later Qt names them otherwise, nothing is done, and the
  keyboard may stay up as it did before. After an `Alert` over a field that had the
  keyboard nothing takes text (the field lost the focus when the alert came): the keyboard
  UIKit starts to bring back is sent down again at once.
- Known behaviour: when a container with a field closes over a field that had the keyboard
  before, the keyboard does not stay. It goes down for about a third of a second and is
  back without an animation, the field below has the keys and takes text again (measured
  on an iPhone 15 Pro Max with iOS 27.2). It comes from the container's field leaving the
  screen, whether or not the app hides the keyboard first; a popup of Qt Quick Controls in
  the app's own window dips as well, shorter and with the keyboard's animation on the way
  back.
- A change of `contentItem`, `backend` or `colorScheme` while the box is open counts from
  the next opening.

### Backends

| | iOS 26 or later | Qt Quick (everywhere, on request) |
|---|---|---|
| Shown as | a view controller presented over the full screen from the top of the window; a `UIVisualEffectView` with `UIGlassEffect`, corner radius 34 | a `Pane` of Qt Quick Controls in the window's overlay, in the app's style; no glass |
| The item | in a transparent Qt Quick window of its own, a child window whose view lies over the glass | in the pane, in the same window |
| Place | the middle of the room between the upper safe area and the keyboard, 16 from each; moved with the keyboard by UIKit (`keyboardLayoutGuide`) | the middle of the window, 16 from its edges; knows no keyboard |
| Dim | black at 20 % | black at 20 % |
| Comes and goes | as an alert: fades and settles from slightly larger in 250 ms, fades out in 200 ms | at once; `closed()` after one turn of the event loop |
| `colorScheme` | the glass's look | ignored: the pane has the style's colors |
| Press beside it | a tap on the dim, VoiceOver's escape | a press on the dim; nothing behind the box gets a press, a hover or a wheel |
| Keys | the item's window has them | the focus stays in the pane: Tab does not walk to the items behind the dim |
| Assistive technology | `accessibilityViewIsModal`; the item's elements are Qt's, with their true screen rectangles, built anew when the item changes (see [Sheet](#assistive-technology-in-a-native-container)) | Qt's, as the rest of the window |

`Automatic` and `Native` show a box only where `nativeAvailable`. The Qt Quick backend
exists for an app's tests, which run the same path on a desktop (the item moves, takes the
box's size, comes back; the same signals in the same order), and for an app that wants one
container everywhere. It imitates nothing: it has the style's surface, not the glass. It is
not a `Popup`: a Popup has no signal for a press beside it and closes by that press or not
at all.

The native box needs one more window per open box: the Qt Quick window of the item, with a
scene graph and a render thread of its own, made at `open()` and deleted after `closed()`.
`Keyboard.inset` (NativeExtras.Shell) is 0 while a field in the box has the keyboard, so
the pages behind stay where they are ([Keyboard](shell.md#keyboard)).

The system's edit menu and loupe (NativeExtras.Text) take the view of the window the text
lies in, so they need nothing for a box. They are part of the hand test.

For an app's tests: the native box's window has the `objectName` `nativeExtrasHostedContent`
(among `QGuiApplication::allWindows()`; a native sheet's window has the same), the Qt Quick
backend's pane `glassBoxContainer` and its dim `glassBoxDim` (in the window's overlay).

### Limits

- In the native box the item lies in another window. What it took from the window it came
  from, or from its parents there, does not come along: the font, palette and locale that
  Qt Quick Controls pass from parent to child (an `ApplicationWindow`'s among them), a
  style's attached properties set on the window or on a parent, `Window.window`,
  `ApplicationWindow.window`, `Overlay.overlay`. Set on the item itself what it needs, or
  bind it from an object of the app. In the Qt Quick backend the window is the same and
  only the parents differ.
- An explicit width or height that equals the one the item asks for cannot be told from
  none and comes back as none: the item follows its implicit size afterwards.
- iPhone is the target. On an iPad the box is the same 320 wide box in the middle; a
  floating or split keyboard does not move it (the keyboard layout guide follows a docked
  keyboard only). Not run on an iPad.
- Rotation: Auto Layout puts the box into the middle of the new room, and Qt's window
  follows its view. In landscape with the keyboard up the room is low (it has a floor of
  44, for which its upper edge gives way), and most forms scroll. Not run on a device.
- The item is laid out before the box takes its height (layouts and positioners are
  polished at once: on the iPhone the box's window got one size at a first opening). An
  item whose height settles only later (an image that loads, a text that is set) makes
  the box follow in steps.
- While the system animates the box to a new height, Qt draws the item at the new size at
  once: for the length of the animation the item's lower edge is cut or shows glass.
- Text larger than the fixed width allows is the item's matter: at large system text sizes
  a row of buttons may need to wrap.
- When accessibility is switched on for the first time while a box is open, Qt's iOS
  plugin logs about a dozen lines "Could not create a11y element for
  QAccessibleInterface(0x0)" (quiaccessibilityelement.mm: an interface none of whose
  ancestors has a window). Asking again, closing the box and opening it again logged
  none, and the box's elements had the right rectangles. The cause was not followed into
  Qt, and VoiceOver itself has not been run: that is part of the hand test.
- UIKit puts a presentation off while a dismissal is under way, so a box opened while the
  one before it fades out appears a moment later. If UIKit ever refuses a presentation
  outright (it logs that itself), the box counts as open without showing: there is no
  public sign of it at the time of the call.
- The transition is not the system's own: UIKit has no public alert container for a view
  of an app. Duration, scale and dim were set by eye against a `UIAlertController`.

## Sheet

A list to choose from, the details of a thing with its buttons, a form: content that comes
up from the lower edge and goes again. `Sheet` gives such an item the system's sheet, with
the system's material, corners, grabber and dim, the system's way of coming and going and
the system's gestures. What is in the sheet stays the app's.

Status: new. The interface, the Qt Quick backend and what the sheet added to the hosting of
the item are covered by an automated test (`tests/auto/sheettest.cpp`). The native sheet
builds and links; it was run on an iPhone 15 Pro Max with iOS 27.2, with touches and text
injected inside Qt and with touches sent through UIKit from inside a test build (so that
the system's own recognizers took part): its geometry over repeated openings, the drag
rule, every way out (also `close()`, a deleted item and a deleted sheet while a finger held
the sheet, and opening and closing in one turn), the keyboard, the rectangles told to
assistive technology. Not run: a real finger, the system's keys, VoiceOver, rotation, an
iPad, and the gallery's page on a device (`tests/manual/dialogs.md`).

### Interface

```qml
import NativeExtras.Dialogs

Item {
    // stands in for where the item lies while no sheet shows it
    visible: false

    Flickable {
        id: list

        // what the sheet takes as its height: the rows, room for the system's grabber
        // above them and for the home indicator below (from the app's own safe area)
        implicitHeight: column.implicitHeight + topMargin + bottomMargin
        contentHeight: column.implicitHeight
        topMargin: 24
        bottomMargin: page.homeIndicatorRoom

        Column {
            id: column
            // ...
        }
    }
}
Sheet {
    id: sheet

    contentItem: list
    dismissible: !saving
    onDismissed: reason => console.log(reason === Sheet.Swipe ? "swiped away" : "closed")
}
```

| Member | |
|---|---|
| `contentItem` | The item to show. Read at `open()` |
| `backend` | `Sheet.Automatic` (default), `Native`, `QtQuick`. Automatic is Native |
| `activeBackend` (read-only) | What the next `open()` uses: `QtQuick` if that is asked for, else `Native`, which shows a sheet only where `nativeAvailable` |
| `nativeAvailable` (read-only) | Whether the native sheet is there: iOS 26 or later |
| `opened` (read-only) | From `open()` until `close()` or another dismissal |
| `dismissible` | `true` (default): a person may send the sheet away with a swipe down or a press beside it. `false`: only `close()` closes it. Counts at once, also while the sheet is open |
| `colorScheme` | The look of the native sheet, of Qt's `Qt.ColorScheme`: `Unknown` (default) is the system's appearance; `Light` and `Dark` are for an item that brings its own colors. Read at `open()` |
| `open()` | Shows the sheet with the item in it and gives the item the keyboard focus |
| `close()` | Closes it |
| `dismissed(reason)` | The sheet is no longer open, after `openedChanged`: `Sheet.Closed` (by `close()`), `Swipe`, `OutsidePress`, or `Withdrawn` |
| `closed()` | The sheet has gone from the screen and the item is back |

- While the sheet is open the item lies in it and has its size; afterwards it is back where
  it was. All that [GlassBox](#glassbox) says of the item holds here: where it goes back
  to, anchors, the keyboard focus, what does not come along into the native container's
  window, one item in one container at a time (a `Sheet` or a `GlassBox`).
- The item is laid out as wide as the window the sheet is shown over. The sheet is as high
  as the item then asks to be (`implicitHeight`) and follows when that changes: content
  that arrives after the sheet opened makes it grow. It never gets more than the system
  gives a sheet (on an iPhone: from below the status bar to the lower edge); an item that
  gets less than it asks for has to scroll, so a sheet's content belongs in a `Flickable`.
- The item fills the sheet down to its lower edge. The room it keeps free is its own: the
  system's grabber lies over its uppermost 15 points (measured on iOS 27.2: a bar 4 high, 6
  below the sheet's edge, in an area that ends at 15), so 24 at the top as in the example
  leaves it clear; and the lower safe area (the home indicator) at the bottom.
- The scale of a floating sheet (below) lies on an item between the sheet's window and the
  app's item: the item's own `scale` stays the app's. What the item shows in its window's
  overlay (a popup, a menu) is not scaled with it.
- A native sheet that does not reach its largest height floats: the system shows it 8 from
  the sides and from the bottom and a little smaller than it is laid out (414 for 430 on an
  iPhone 15 Pro Max), with all it holds. The item is drawn at that scale; nothing in it has
  to know.
- With the keyboard the system makes the sheet higher by the keyboard's height, and the
  item ends at the keyboard's upper edge. The pages behind do not move
  ([Keyboard](shell.md#keyboard)).
- Whose a drag on the item is, is decided once, when the finger has travelled 6 points:
  - sideways: the item's (a `Slider`, a list that goes sideways, a row that is swiped, a
    selection in a field); the sheet stays;
  - up or down where nothing scrolls: the sheet's. It moves, and a press under the finger
    is cancelled;
  - up or down over a `Flickable` that can scroll vertically (more content than room; one
    that a `PlatformScroller` scrolls counts, wherever it lies in the item: in a `Page`, in
    a layout, under another item): the list's, with one exception: a finger that goes down
    over a list at its beginning moves the sheet. A list that reaches its beginning under
    the finger stays where it is, and the sheet does not take over.
  A drag on the grabber or on the dim moves the sheet.
- `close()` tells `dismissed(Sheet.Closed)` at once and `closed()` when the sheet has gone.
  A person's dismissal is told when the sheet has gone, since a swipe may be taken back
  halfway: then the item is back and `openedChanged`, `dismissed(Sheet.Swipe)` or
  `dismissed(Sheet.OutsidePress)` and `closed()` come in a row. VoiceOver's escape gesture
  counts as the press (answered by the sheet's own view; called from a test build, not run
  with VoiceOver). A sheet that cannot stay (its item or its
  window was deleted, the system dismissed what presented it) tells
  `dismissed(Sheet.Withdrawn)` and `closed()`.
- An `open()` from a handler of `dismissed` opens a new sheet, and the one that went tells
  no `closed()`; from a handler of `openedChanged` it tells no `dismissed()` either.
  `open()` while a sheet is still on its way out after `close()` takes that one away at
  once, without its `closed()`, unless the new one cannot be shown: then `closed()` comes
  for the one that went. `close()` while a finger holds the sheet, or while it still comes
  up, closes it when that is through. What the app opens right after such a `close()` (a
  `GlassBox`, an `Alert`, another sheet) is not presented over the sheet that goes: it
  comes when that one has gone, and stays. Deleting an open sheet takes it away, gives the item
  back and tells nothing; a sheet may be deleted from any of its handlers.
- `open()` does nothing while the sheet is open. Without an item, with an item that is in
  another container, without a window to show it over and where the backend has no sheet,
  it warns and `opened` stays false: check `opened` after `open()` and show the app's own
  sheet otherwise.
- With `dismissible: false` a swipe makes the native sheet give a little and spring back,
  and a press beside it does nothing: for a form while its call runs.
- A native sheet that closes takes with it what is presented over it: an `Alert` ends as
  one closed without a button, `finished(-1)`, a `GlassBox` or a `Sheet` over it as
  `Withdrawn`. A `GlassBox` or another `Sheet` may be opened over a sheet; when it closes,
  the sheet below has the keys again, and when all have gone, the app's window.
- The sheet belongs to the window of its first ancestor that is an item in a window, as a
  `GlassBox`; it may be declared in a `Page` of Qt Quick Controls or in a popup that is
  closed.

### Backends

| | iOS 26 or later | Qt Quick (everywhere, on request) |
|---|---|---|
| Shown as | a view controller presented as a page sheet (`UISheetPresentationController`) with one detent, the system's material behind a clear view | a `Pane` of Qt Quick Controls at the lower edge of the window's overlay, in the app's style |
| The item | in a transparent Qt Quick window of its own, a child window whose view lies in the sheet | in the pane, in the same window |
| Size | as wide as the system makes a sheet; as high as the item asks, at most the largest detent; higher by the keyboard | as wide as the window; as high as the item asks, at most the window; knows no keyboard |
| Dim, corners, grabber | the system's | a dim of black at 20 %; no grabber |
| Comes and goes | the system's transition | at once; `closed()` after one turn of the event loop |
| A person sends it away | a swipe down (`Swipe`), a press beside it or VoiceOver's escape (`OutsidePress`) | a press on the dim (`OutsidePress`); nothing behind the sheet gets a press, a hover or a wheel |
| `dismissible: false` | UIKit's `modalInPresentation` | the press does nothing |
| `colorScheme` | the sheet's appearance | ignored |
| Drags | the rule above | none: the pane does not move |

`Automatic` and `Native` show a sheet only where `nativeAvailable`. The Qt Quick backend
exists for an app's tests, which run the same path on a desktop (the item moves, takes the
sheet's size, comes back; the same signals in the same order), and for an app that wants
one container everywhere. It imitates nothing. It has no swipe: an app's tests on a desktop
can produce `OutsidePress`, `Closed` and `Withdrawn`, not `Swipe`.

For an app's tests: the Qt Quick backend's pane has the `objectName` `sheetContainer` and
its dim `sheetDim` (in the window's overlay).

### Assistive technology in a native container

The item's elements are Qt's. Their rectangles are right because Qt's view lies where the
screen is, seen from the container (the sheet moves and is shown at a scale, so a view in it
is kept aligned with the window: at every layout, after the keyboard, after a finger left
the sheet, and by a look four times a second for what UIKit does not tell).

Qt's iOS plugin forgets a view's accessibility elements only for top-level windows, and a
container's window is a child window: without help, assistive technology would keep the
elements of its first look when rows come and go. While assistive technology is in use the
hosting core asks Qt's view to forget them a tenth of a second after the window drew (at
most twice a second while it keeps drawing) and tells UIKit that the layout changed when
they differ. It does that through
`clearAccessibleCache`, a method of Qt's iOS plugin that is not public Qt API, and only if
the view has it: with a Qt that has none the elements go stale as before, and nothing else
happens. Both containers get it. The guarded call lives in Core, which Dialogs links for
it.

### Limits

- All limits of the native [GlassBox](#limits) that speak of the item's own window hold
  (what does not come along, the first accessibility lines in the log, a presentation that
  UIKit puts off).
- The drag rule knows a `Flickable` and nothing else that is dragged up or down: a
  `Tumbler` or a `PathView`, a vertical `Slider`, a `DragHandler` or a `MouseArea` that
  follows a vertical drag lose their touch to the sheet. A `Flickable` that scrolls
  sideways only does not count as one that scrolls up and down.
- A second finger that comes down while the first one is still undecided joins the same
  decision. Two fingers at once were not run.
- What UIKit itself does with the text cursor's rectangle of a field in a native container
  is off by the place of the item's window: Qt gives the rectangle in that window's
  coordinates and names the top-level window's view for it. The edit menu and the loupe of
  NativeExtras.Text map by themselves and are right (seen for the edit menu in a floating
  sheet). The same holds in a glass box.
- Landscape: in compact height the system shows a sheet over the full screen; that default
  is kept. Not run on a device.
- An iPad was not run. There the system may centre a sheet as a floating form, for which a
  detent's value is counted without the lower safe area, and the keyboard may float: what
  the height and the keyboard's edge are there is not known.
- UIKit says nothing when it refuses a presentation. A sheet that has not come up a second
  after `open()` (seen in no run) is given up and told as `Withdrawn`.
- While the system animates a sheet to a new height (rows that come or go, the change
  between floating and full, the keyboard, the spring back after a drag upward beyond the
  sheet's height), the item has the new height at once and the shown sheet gets there
  over the length of the system's spring, about 0.4 s. Until then a sheet that gets lower
  shows a band of bare sheet below the item; a sheet that gets higher cuts the item at
  its shown lower edge (the system's own clipping, round corners included); and what the
  item anchors to its own lower edge jumps to its last place and waits there. Measured
  for a footer 40 points above the lower edge on an iPhone 15 Pro Max, its largest
  distance from its place on the shown sheet: 49 points after such a drag, 77 when rows
  were removed, 191 when rows were added, 397 from floating to full, 533 back. What hangs
  from the item's top stays where it is through all of them, within a point. So build a
  sheet's item from the top down, and keep buttons below the content in the flow instead
  of anchoring them to the lower edge
  ([decision 0048](decisions/0048-a-sheet-of-the-system-for-an-item-of-the-app.md)).
- Under a finger that drags a sheet very slowly upward beyond its height, the item moves
  in whole points while the sheet's edge moves in pixels: against the edge it steps by up
  to a point (measured; the same decision).
- The item's `scale` and `transformOrigin` are the sheet's while it is open and come back
  afterwards.

## The module

- Frameworks: UIKit and QuartzCore on iOS, AppKit on macOS.
- The Qt Quick backends import QtQuick.Controls; the alert's also QtQuick.Layouts. An app
  needs Qt Quick Controls at run time.
- The backends of each type implement one private C++ interface (`alertbackend_p.h`,
  `glassboxbackend_p.h`, `sheetbackend_p.h`); recording backends in `tests/auto` test the
  types without showing anything. The Qt Quick backends of `GlassBox` and `Sheet` share one
  pane (`quickcontainer_p.h`, `QtQuickContainer.qml`), and all containers one hosting of the
  item (`hostedcontent_p.h`).
- The Qt Quick backends make their items with the QML engine and context of the `Alert`,
  `GlassBox` or `Sheet` itself, so such an object may be declared where its parent item has
  no QML context (in a `Page` of Qt Quick Controls).
- On iOS, from the time an app makes its first `Sheet`, the module follows the keyboard's
  notifications (two observers that keep the keyboard's last frame): UIKit has no call
  that tells where the keyboard is, and a sheet has to know its edge when it comes up.
- The module stands alone. An app that does not link it gets none of it.
