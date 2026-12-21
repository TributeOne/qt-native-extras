# Text (`NativeExtras.Text`)

The system's own parts for text in Qt Quick:

- for a text selection that the app draws itself: a style that turns Qt's own edit menu and
  handles off (`Qt::ImhNoEditMenu | Qt::ImhNoTextHandles`) and draws its handles, but wants the
  system's menu over the selection ([decision 0040](decisions/0040-system-edit-menu-for-qt-text.md)):
  `TextEditMenu` and `TextLoupe`;
- the text size the user chose in the system's settings, as a factor for the sizes an app or a
  style sets itself ([decision 0044](decisions/0044-system-text-size-as-a-factor.md)):
  `TextScale`.

Status: new. The interfaces are covered by automated tests against recording backends
(`tests/auto/texteditmenutest.cpp`, `tests/auto/textloupetest.cpp`); `TextScale`'s table and
change signals by `tests/auto/textscaletest.cpp`. None of them has been run on a device yet
(`tests/manual/text.md`); for the loupe that run decides whether the system's loupe can show
Qt's content.

## TextEditMenu

```qml
import NativeExtras.Text

TextEditMenu {
    id: editMenu

    onTriggered: (action, text) => {
        switch (action) {
        case "cut": field.cut(); break;
        case "copy": field.copy(); break;
        case "paste":
            field.remove(field.selectionStart, field.selectionEnd);
            field.insert(field.cursorPosition, text);
            break;
        case "select": field.selectWord(); break;
        case "selectAll": field.selectAll(); break;
        }
    }
}

// at a long press, or when a handle is let go:
editMenu.show(field, selectionRect, ["cut", "copy", "paste", "selectAll", "lookUp",
                                     "share", { id: "translate", title: qsTr("Translate") }],
              field.selectedText)
```

| Member | |
|---|---|
| `supported` | the system has an edit menu for text drawn by Qt: iOS (16 or later; the toolkit's iOS code needs 17). False elsewhere, macOS included: there an app opens a context menu, for example with `PopupMenu` |
| `opened` | the menu is open |
| `show(item, rect, actions, selectedText)` | shows the menu pointing at `rect` in `item`'s coordinates. `actions`, in this order: `"cut"`, `"copy"`, `"paste"`, `"select"`, `"selectAll"`, `"lookUp"`, `"share"`, or `{ id, title }` of the app's own; `"lookUp"` and `"share"` also as `{ id, title }` to give the label. `selectedText` is what Look Up and Share get. Replaces a menu that is open. Returns false when nothing is shown (not supported, no item in a window, no action left) |
| `hide()` | closes it without a choice; `closed` follows |
| `triggered(action, text)` | the user chose `action`, its name or the app's id. For `"paste"` `text` is the pasteboard's text; empty for the others |
| `closed()` | the menu has gone, with a choice or without |

- The toolkit edits nothing: the app cuts, copies, selects and inserts in its own item.
- Cut, Copy, Paste, Select and Select All are UIKit's own commands, with UIKit's labels and in
  the app's order, as Flutter's engine builds the menu (FlutterTextInputPlugin.mm,
  `editMenuInteraction:menuForConfiguration:suggestedActions:`). Paste is offered only when
  the pasteboard has text (`hasStrings`, which asks no permission). Select is UITextView's
  entry in the menu at a caret: the app selects the word there (`selectWord()`).
- UIKit builds these commands from the standard edit actions the menu's view can perform
  (`UIResponderStandardEditActions`; Apple's documentation of `UIEditMenuInteraction`: "an edit
  menu interaction generates a menu that includes commands for the standard edit actions your
  view implements"). A system action that UIKit does not suggest is left out of the menu, with
  no entry of the toolkit's own in its place.
- Paste: the pasteboard is read inside the system's paste command, so the system shows no
  "Allow Paste" question; the text comes with `triggered`. Reading it later through Qt's
  clipboard (`QClipboard`, `TextEdit.paste()`) would ask.
- Look Up and Share are shown by UIKit (`UIReferenceLibraryViewController`,
  `UIActivityViewController`) with `selectedText`; their labels are the app's, "Look Up" and
  "Share…" in English by default, as UIKit names its own only through private actions.
- While the menu is open, a view of the toolkit lies over Qt's view; it lets every touch
  through. A tap beside the menu closes it (`closed`).

Not done: the menu does not follow the selection while it scrolls (an app hides it and shows it
again), and Search Web, Translate and Live Text are not offered.

The field needs `Qt::ImhNoEditMenu`: without it, Qt's own menu for the field (Qt 6.11.3,
qiostextinputoverlay.mm) and the one NativeExtras.Physics opens after two taps or a long press
in a field once the app has a `PlatformScroller` (texttaps_p.h) replace this one. With
`Qt::ImhNoTextHandles` as well, NativeExtras.Physics leaves a long press in the field to the
style: it neither takes the focus nor moves the caret nor selects. Without that hint, a long
press there gives an editable field the caret at the finger (never a word, as in UIKit), and a
read-only one the word.

## TextLoupe

```qml
import NativeExtras.Text

TextLoupe { id: loupe }

// in a handle's DragHandler, in the text item's coordinates; the caret snapped to the text
function caretAt(p) {
    const r = textItem.positionToRectangle(textItem.positionAt(p.x, p.y));
    return Qt.rect(r.x, r.y, 2, r.height);
}
onActiveChanged: active ? loupe.begin(textItem, centroid.position, caretAt(centroid.position), true)
                        : loupe.end()
onCentroidChanged: loupe.move(centroid.position, caretAt(centroid.position), true)
```

| Member | |
|---|---|
| `supported` | the system has a loupe for text drawn by Qt: iOS 17 or later (`UITextLoupeSession`). False elsewhere |
| `active` | the loupe is shown |
| `begin(item, point, caretRect, tracksCaret)` | shows the loupe at `point`, the finger, in `item`'s coordinates; `caretRect` is the caret's or the dragged handle's rectangle there, an empty rect for none; with `tracksCaret` the loupe stays on the caret (below). A loupe that is shown ends first. False when nothing is shown: not supported, no item in a window, or the system declines |
| `move(point, caretRect, tracksCaret)` | moves it, in the coordinates of the item given to `begin()`; with `tracksCaret` it follows the caret instead of the finger. Ends the loupe when that item is gone |

How to drive it as iOS does over its own text, during a long press, a caret drag or a handle
drag (Apple's documentation of `UITextLoupeSession`, `move(to:withCaretRect:trackingCaret:)`:
the point is "the location of the gesture", the caret rect "the current position of the caret
handle", and tracking the caret needs a valid rect):

- `point`: the finger, as the gesture reports it, at every move.
- `caretRect`: the caret at the text position under the finger, snapped to the text layout:
  for a `TextEdit` or `TextInput`, `positionToRectangle(positionAt(x, y))` (for a handle,
  the rectangle of the position the handle stands at).
- `tracksCaret`: true. The loupe then stays on the caret's line and moves from line to line
  with it; only along the line does it follow the finger. With false it follows the finger
  everywhere, also between the lines.
| `end()` | hides it |

- On iOS the loupe is UIKit's own (`UITextLoupeSession`: `beginLoupeSessionAtPoint:
  fromSelectionWidgetView:inView:`, `moveToPoint:withCaretRect:trackingCaret:`, `invalidate`),
  over Qt's view, with UIKit's look, size, place above the finger and animations. Without a
  selection widget of UIKit (Qt draws the handles) it appears without starting from one.
- The app draws the handles and the caret; the loupe magnifies what Qt shows under it. On an
  iPhone 15 Pro Max with iOS 27.2 it showed Qt's text and the caret drawn by Qt, followed the
  finger, and its content matched what Qt rendered under it in every picture taken during a
  drag (about four pictures a second).
- UIKit shows the loupe only while a touch drives it: begun and moved without a finger on the
  screen (the gallery's sweep button), the session is active but nothing appears. Handle drags
  and long presses always have one.

## TextScale

`TextScale` (a singleton) gives the text size the user chose in the system's settings as a
factor, as Flutter does with `MediaQuery.textScaleFactor`: an app or a style multiplies the
pixel sizes it sets itself, and they follow the setting while the app runs.

```qml
import NativeExtras.Text

Text { font.pixelSize: 17 * TextScale.factor }
```

| Property | |
|---|---|
| `factor` | The system's text size relative to its default. On iOS the Flutter engine's table (below); 1.0 for a step the table does not know, in an app extension and on every other platform |
| `category` | The system's step: `"extraSmall"`, `"small"`, `"medium"`, `"large"` (the default), `"extraLarge"`, `"extraExtraLarge"`, `"extraExtraExtraLarge"`, `"accessibilityMedium"`, `"accessibilityLarge"`, `"accessibilityExtraLarge"`, `"accessibilityExtraExtraLarge"`, `"accessibilityExtraExtraExtraLarge"`. Empty when unknown or not on iOS |

Both are read-only and change together; each signal comes only when its value changed.

On iOS the step is Dynamic Type, `UIApplication.preferredContentSizeCategory`, read when a
`TextScale` is created and again at every `UIContentSizeCategoryDidChangeNotification`. The
factor is the Flutter engine's (3.41.7, `FlutterViewController.mm` `textScaleFactor`): the
size of body text at the step over 17, its size at the default step `"large"`:

| Step | Body size | `factor` |
|---|---|---|
| extraSmall | 14 | 0.824 |
| small | 15 | 0.882 |
| medium | 16 | 0.941 |
| large | 17 | 1.0 |
| extraLarge | 19 | 1.118 |
| extraExtraLarge | 21 | 1.235 |
| extraExtraExtraLarge | 23 | 1.353 |
| accessibilityMedium | 28 | 1.647 |
| accessibilityLarge | 33 | 1.941 |
| accessibilityExtraLarge | 40 | 2.353 |
| accessibilityExtraExtraLarge | 47 | 2.765 |
| accessibilityExtraExtraExtraLarge | 53 | 3.118 |

As in Flutter the factor is linear in the body size, has no upper limit, and the accessibility
steps count whether or not the app asks for them. In an app extension, which has no
`UIApplication.sharedApplication`, the toolkit reads nothing and the factor stays at 1.0 (it
tells an extension by the `NSExtension` key of its Info.plist, as Flutter does). On the other
platforms there is no setting to follow: `category` is empty and `factor` 1.0.

QML makes one singleton per engine; every one of them follows the setting.

Qt's own theme fonts already follow Dynamic Type on iOS when an app sets no font: Qt maps them
to UIKit's text styles (`qcoretextfontdatabase.mm`, body text to `UIFontTextStyleBody`) and
builds its font database again at `UIContentSizeCategoryDidChangeNotification`
(`qiostheme.mm`). `factor` is meant for the pixel sizes an app or a style sets itself;
applied on top of Qt's default font it would scale twice.
