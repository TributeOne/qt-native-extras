# 0038. A popup menu is a Menu of Qt Quick Controls, opened natively where the system has it

Status: accepted (2026-12-16)

## Context

The first app opens about a dozen menus from buttons ("…" of a page or a row). They are `Menu`s
of Qt Quick Controls whose entries change before each opening, come from an `Instantiator`, or
are hidden. The app wants them as the system's menu or in its own style, chosen per device while
it runs.

What Qt has (qt-docs 6.11, Popup.popupType): a Menu with `popupType: Popup.Native` becomes the
system's menu where the platform supports it, "normally only" on desktop platforms; its delegates
are not used then. On macOS that is an NSMenu. On iOS Qt's native menu is not the system's menu
of today: Qt 6.11.3 shows a `UIMenuController` strip or a `UIPickerView` (qiosmenu.mm). UIKit
opens its menus (UIMenu) itself, from a button or a long press; whether one can be opened from
code at a point is not yet known.

Options: a type with entries of its own, or one that reads the app's Menu.

## Decision

`NativeExtras.Menus` has `PopupMenu`, which takes the app's `Menu` and opens it with `popup(item)`.

- On macOS the Native backend is Qt's own: `PopupMenu` sets the Menu's `popupType` to
  `Popup.Native` and gives it back the type it had for the QtQuick backend. Qt emits the Menu's
  `aboutToShow` before it reads the entries, at every opening.
- `backend`, `activeBackend` and `nativeAvailable` as on `AppShell` and `Alert`, chosen at each
  `popup()`.
- iOS gets a Native backend only if a spike on a device finds a good way to open a UIMenu from
  code. Until then `nativeAvailable` is false there.

## Consequences

- The app keeps one description of its menus. In the system's menu they are plain entries: text,
  enabled, checkable, separators, submenus; delegates and styling are not shown.
- The module has no native code of its own on macOS, and the NSMenu is tested by hand.
- A Menu that is opened directly with `Menu.popup()` is not affected.
