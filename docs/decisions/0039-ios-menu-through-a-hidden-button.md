# 0039. On iOS the system's menu opens through a hidden button's primary action

Status: accepted (2026-12-17)

## Context

`PopupMenu` ([0038](0038-menus-from-qt-quick-menus.md)) opens a Menu of Qt Quick Controls as the
system's menu. On iOS Qt's own native menu is not the system's menu of today (Qt 6.11.3,
qiosmenu.mm: a `UIMenuController` strip or a `UIPickerView`), so PopupMenu needs code of its
own there. The app's button is a Qt Quick item; its tap arrives at Qt, not at UIKit.

UIKit opens a `UIMenu` only itself: from a control whose menu is its primary action
(`showsMenuAsPrimaryAction`), or from a `UIContextMenuInteraction` after a long press. Options
tried on a device and in the simulator:

1. A lasting transparent `UIButton` over the Qt button, moved with it. The tap lands on UIKit.
   Every button that opens a menu needs a view of its own that follows it, also in lists that
   scroll.
2. `UIEditMenuInteraction.presentEditMenu` (iOS 16): opens from code at a point, but as the
   horizontal edit menu strip, not as the list of a button's menu.
3. A hidden `UIButton` with the menu, placed on the item when the app asks for the menu, and
   its `performPrimaryAction` (UIControl, iOS 17.4). The menu opened in 8 to 45 ms, at the
   item, did not block, and `dismissMenu` closed it.

## Decision

Option 3, for iOS 17.4 and later: PopupMenu reads the Menu itself (visible `MenuItem`s with
text, enabled, checkable and checked, `icon.name` as an SF Symbol, `MenuSeparator`, sub-`Menu`)
and builds a `UIMenu` from it, opened through a hidden button on the item.

- PopupMenu plays the Menu's part: it emits the Menu's `aboutToShow` before it reads the
  entries, and its `aboutToHide` when the menu begins to go and `closed` when it has gone. The
  Menu of Qt Quick Controls is not opened.
- A chosen entry is triggered as Qt's own native menu does it (Qt 6.11.3,
  qquicknativemenuitem.cpp): an Action's entry triggers the Action; a MenuItem is toggled when
  it is checkable, then emits `clicked` and so `triggered`.
- Separators become sections (inline menus): UIKit has no separator element.
- `PopupMenu.destructive`, attached to a MenuItem, gives it
  `UIMenuElementAttributesDestructive`. It has no effect on macOS and with the QtQuick backend.
- Before iOS 17.4 `nativeAvailable` is false and every menu opens as the Menu of Qt Quick
  Controls.

## Consequences

- The menu relies on `performPrimaryAction` opening the menu of a button that is hidden.
  UIKit documents the method for controls, not for hidden ones; a later iOS may refuse it or
  show the menu elsewhere. Should the menu not show within a second, PopupMenu counts it as
  closed (a warning in the log), so the app's next `popup()` is not refused; the gallery's
  Menus page and `tests/manual/menus.md` are the check after each iOS release.
- Which entries the app hid is read from `QQuickItemPrivate::explicitVisible`, Qt's private
  API: an entry of a Menu that is not open is never `visible`. The module links
  `Qt6::QuickPrivate` and is tied to the Qt version it is built with.
- The menu's place is taken when it opens and does not follow the item.
- The Menu's `visible` and `opened` stay false while the system's menu is open on iOS, and its
  `close()` does not close it.
- The choice and the menu's signals are tested against a recording backend; the UIMenu itself
  on a device.
