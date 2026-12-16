# Popup menus (`NativeExtras.Menus`)

`PopupMenu` opens a `Menu` of Qt Quick Controls as the system's menu, or as the Menu itself in
the app's style ([decision 0038](decisions/0038-menus-from-qt-quick-menus.md)).

Status: new. The interface and the Qt Quick backend are covered by an automated test
(`tests/auto/popupmenutest.cpp`). The system's menu on macOS has not been run by hand yet
(`tests/manual/menus.md`).

## Interface

```qml
import QtQuick.Controls
import NativeExtras.Menus

Button {
    id: more

    text: qsTr("More")
    onClicked: moreMenu.popup(more)

    PopupMenu {
        id: moreMenu

        menu: Menu {
            MenuItem { text: qsTr("Rename"); onTriggered: page.rename() }
            MenuSeparator {}
            MenuItem { text: qsTr("Delete"); onTriggered: page.remove() }
        }
    }
}
```

| Type | Properties, methods |
|---|---|
| `PopupMenu` | `menu`: a `Menu` of Qt Quick Controls. `backend`: `PopupMenu.Automatic` (default), `Native`, `QtQuick`. `activeBackend` (read-only): what the next `popup()` uses, `Native` or `QtQuick`. `nativeAvailable` (read-only). `popup(item)`: opens the menu below `item`, as `Menu.popup(item, 0, item.height)` does; without an item at the mouse |

- The entries are the Menu's own, read at every opening after its `aboutToShow`: entries
  that the app fills there, or inserts and removes in between, are the ones shown.
- What the menu does is the Menu's: `MenuItem.triggered`, `checked`, `Menu.aboutToHide`.
- A change of `backend` counts from the next `popup()`. A Menu opened directly with
  `Menu.popup()` is not affected.

## Backends

| | macOS | Qt Quick (everywhere) |
|---|---|---|
| Shown as | an NSMenu, by Qt: the Menu's `popupType` is set to `Popup.Native` for the opening | the Menu as it is: its `popupType` is set back to what it was before `PopupMenu` first opened it |
| Entries | text, enabled, checkable, separators, submenus; delegates and the style are not used (qt-docs 6.11, Popup.popupType) | everything the Menu has |

`Automatic` is Native on macOS. Elsewhere `nativeAvailable` is false. On iOS Qt's own native
menu is not the system's menu of today (Qt 6.11.3, qiosmenu.mm: a `UIMenuController` strip
or a `UIPickerView`), so the Native backend there needs code of its own; whether UIKit lets
a menu be opened from code at a point is still to be tried on a device.

- The module has no native code: it links nothing but Qt Quick. The app's Menu needs Qt
  Quick Controls.
- The module stands alone. An app that does not link it gets none of it.
