# Alerts (`NativeExtras.Dialogs`)

`Alert` asks a question or tells something, with a few buttons, as a dialog or as an action
sheet. It is shown by the system or by Qt Quick Controls in the app's style
([decision 0037](decisions/0037-alerts-of-our-own.md)).

Status: new. The interface and the Qt Quick backend are covered by an automated test
(`tests/auto/alerttest.cpp`). The system's alerts build and link; they have not been run by
hand yet (`tests/manual/dialogs.md`).

## Interface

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
- The alert belongs to the item it is declared in (its first ancestor that is an item): it
  is shown in that item's window, and an action sheet on an iPad points at that item.
- Forms, lists to choose from and anything with fields are not alerts: they stay with the
  app.

## Backends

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

- Frameworks: UIKit on iOS, AppKit on macOS. The Qt Quick backend imports QtQuick.Controls
  and QtQuick.Layouts.
- The module stands alone. An app that does not link it gets none of it.
