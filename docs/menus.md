# Popup menus (`NativeExtras.Menus`)

`PopupMenu` opens a `Menu` of Qt Quick Controls as the system's menu, or as the Menu itself in
the app's style ([decision 0038](decisions/0038-menus-from-qt-quick-menus.md); on iOS
[decision 0039](decisions/0039-ios-menu-through-a-hidden-button.md)).

Status: new. The interface, the Qt Quick backend, and what PopupMenu hands the system's menu on
iOS and does with the choice are covered by an automated test (`tests/auto/popupmenutest.cpp`).
The UIMenu was opened and an entry chosen on an iPhone; the hand test (`tests/manual/menus.md`)
has not been done on macOS or iOS yet.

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
            MenuItem {
                text: qsTr("Delete")
                icon.name: "trash"
                PopupMenu.destructive: true
                onTriggered: page.remove()
            }
        }
    }
}
```

| Type | Properties, methods |
|---|---|
| `PopupMenu` | `menu`: a `Menu` of Qt Quick Controls. `backend`: `PopupMenu.Automatic` (default), `Native`, `QtQuick`. `activeBackend` (read-only): what the next `popup()` uses, `Native` or `QtQuick`. `nativeAvailable` (read-only). `popup(item)`: opens the menu below `item`, as `Menu.popup(item, 0, item.height)` does; without an item at the mouse (the system's menu on iOS: at the Menu's `parent`). Does nothing while the system's menu of iOS is open. `close()`: closes the open menu with every backend, see below |
| `PopupMenu.destructive` | attached to a `MenuItem`: the system's menu on iOS shows it as an entry that destroys something (red). No effect on macOS and with the QtQuick backend |

- The entries are the Menu's own, read at every opening after its `aboutToShow`: entries
  that the app fills there, or inserts and removes in between, are the ones shown.
- An item whose `visible` the app set to false is not in the menu, with every backend; set
  in `aboutToShow` it counts for that opening. Separators stay as the Menu has them, also
  next to a hidden item.
- What the menu does is the Menu's: `MenuItem.triggered`, `checked`, `Menu.aboutToHide`.
- A change of `backend` counts from the next `popup()`, also from Native back to QtQuick on
  macOS: Qt 6.11.3 keeps a Menu native once it has a native menu, whatever its `popupType`
  says (qquickmenu.cpp, `QQuickMenuPrivate::resolvedPopupType`), so PopupMenu removes Qt's
  native menu before it opens the Menu as itself (`QQuickMenuPrivate::removeNativeMenu`,
  private API of Qt). A Menu opened directly with `Menu.popup()` is not affected.
- The QtQuick backend gives the Menu the `popupType` it had when `PopupMenu` first opened it
  (or first after `menu` was set). A `popupType` that the app sets later is not taken over.
- With the Native backend `popup()` may not return before the menu has closed again, and a
  native menu has only part of the Menu's API: `x`, `y`, `visible`, `opened`, `title`,
  `count`, `contentData`, `contentChildren` (without visual children), `contentModel`,
  `open()`, `popup()`, `close()` and the signals `opened()`, `closed()`, `aboutToShow()`,
  `aboutToHide()` (Qt 6.11.3, the Menu's documentation in qquickmenu.cpp, "Limitations when
  using native menus"). So code after `popup()` may run after the menu has closed, and with
  the QtQuick backend it runs while the menu opens. On iOS `popup()` returns at once.
  An item's `visible` is honoured on macOS too, although that list leaves it out: Qt does
  not hand it to the NSMenu (Qt 6.11.3, qquicknativemenuitem.cpp, `QQuickNativeMenuItem::sync`),
  so PopupMenu sets it on Qt's native items in the Menu's `aboutToShow`, after the app's
  own handlers of it.

## The system's menu on iOS

The Menu of Qt Quick Controls is not opened: PopupMenu reads it and opens a `UIMenu` through a
hidden button placed on the item ([decision 0039](decisions/0039-ios-menu-through-a-hidden-button.md)).

- Read at every opening, after the Menu's `aboutToShow`, which PopupMenu emits (and each
  sub-Menu's, before it reads that): the `MenuItem`s, `MenuSeparator`s and sub-`Menu`s whose
  `visible` the app has not set to false. A `MenuItem` gives its `text`, `enabled`,
  `checkable` and `checked` (a check mark), its `icon.name` as the name of an SF Symbol, and
  `PopupMenu.destructive`. A sub-Menu gives its `title` and entries; a disabled one is a
  disabled entry. The rest of an entry (delegates, `icon.source`, fonts, colors) is not shown.
- Separators divide the entries into sections; UIKit draws the line between them.
- Choosing an entry does what Qt's own native menu does: an entry with an `Action` triggers
  the Action; a `MenuItem` is toggled when it is checkable, then emits `clicked` and
  `triggered`. An entry that was disabled or deleted while the menu was open does nothing.
- Then the Menu's `aboutToHide` (the menu begins to go) and `closed` (it has gone), also when
  the menu goes without a choice. The order is: `aboutToShow`, `triggered`, `aboutToHide`,
  `closed`, as with the QtQuick backend.
- While the system's menu is open, the Menu's `visible` and `opened` stay false and its own
  `close()` does nothing; the menu does not follow the item when it moves.
- `PopupMenu.close()` takes the system's menu away (UIKit's `dismissMenu` of the button's
  context menu interaction), as a dismissal by the user does: the Menu hears `aboutToHide`
  and `closed` at once, and nothing is triggered. A choice that UIKit sends after `close()`
  is dropped. Call it when the page under the menu is covered or its data goes away.

`PopupMenu.close()` closes the menu of the other backends too: there it calls the Menu's
`close()`, which on macOS also ends Qt's own native menu (the NSMenu's `cancelTracking`).
Without an open menu it does nothing.

## Backends

| | macOS | iOS 17.4 or later | Qt Quick (everywhere) |
|---|---|---|---|
| Shown as | an NSMenu, by Qt: the Menu's `popupType` is set to `Popup.Native` for the opening | a UIMenu, by PopupMenu (above) | the Menu as it is: its `popupType` is set back to what it was before `PopupMenu` first opened it |
| Entries | text, enabled, checkable, separators, submenus; hidden items left out; delegates and the style are not used (qt-docs 6.11, Popup.popupType) | text, enabled, checkable, SF Symbol, destructive, separators, submenus; hidden entries left out | everything the Menu has |

`Automatic` is Native on macOS and on iOS 17.4 or later. Elsewhere, and on older iOS,
`nativeAvailable` is false. On iOS Qt's own native menu is not the system's menu of today
(Qt 6.11.3, qiosmenu.mm: a `UIMenuController` strip or a `UIPickerView`), so the Native
backend there is the module's own (`popupmenu_ios.mm`).

- Native code only on iOS (Objective-C++, UIKit). The module links Qt's private
  `Qt6::QuickPrivate` to tell which entries the app hid, and on macOS also
  `Qt6::QuickTemplates2Private` and `Qt6::GuiPrivate` to hide them in Qt's native menu
  (`popupmenu_macos.cpp`), and so is tied to the Qt version it is built with. The app's Menu
  needs Qt Quick Controls.
- The module stands alone. An app that does not link it gets none of it.
