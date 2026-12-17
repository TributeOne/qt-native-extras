# 0040. The system's edit menu for text that Qt draws, with the app doing the edits

Status: accepted (2026-12-17)

## Context

A style that draws its own selection handles over Qt Quick text (a TextField or TextEdit
with Qt's own menu and handles turned off, `Qt::ImhNoEditMenu | Qt::ImhNoTextHandles`) wants
the system's edit menu on iOS: Cut, Copy, Paste, Select All, Look Up, Share, in the system's
look and with its labels. Qt 6.11.3 shows its own fields' menu with `UIMenuController`
(qiostextinputoverlay.mm), deprecated since iOS 16, and only for its own selection.

Flutter shows the system's menu for its own text since iOS 16 (SystemContextMenu, Flutter
3.47.9 widgets/system_context_menu.dart; engine FlutterTextInputPlugin.mm): a
`UIEditMenuInteraction` on its text input view, presented at a target rect, its menu built
from the requested items, UIKit's own commands taken from the suggested actions, Paste read in
the view's `paste:`, Look Up and Share shown by UIKit's own view controllers.

## Decision

A new module, `NativeExtras.Text`, has `TextEditMenu`: `show(item, rect, actions,
selectedText)`, `hide()`, `triggered(action, text)`, `closed()`, `supported`.

- On iOS a view of the toolkit lies over Qt's view while the menu is open, lets every touch
  through and carries the `UIEditMenuInteraction`. It says it can perform the system's actions
  the app asked for, so they are UIKit's own commands with UIKit's labels, in the app's order.
- The toolkit edits nothing: the app gets `triggered` and edits its text. For Paste the
  pasteboard is read inside the system's paste command and handed over with the signal, so the
  system asks no permission; reading it later through Qt's clipboard would.
- Look Up and Share show UIKit's views of the selected text the app passes; their labels come
  from the app (English by default), as UIKit names them only through private actions.
- `supported` is false elsewhere, macOS included (an app there opens a context menu with
  `PopupMenu`), and the app shows its own toolbar.

## Consequences

- The app keeps its text, selection and clipboard writes in Qt; the toolkit reads the
  pasteboard only for Paste.
- Whether UIKit routes its commands to the toolkit's view while Qt's own responder holds the
  keyboard is checked on a device (`tests/manual/text.md`).
- The interface is tested against a recording backend; the menu itself by hand.
