# Text selection (`NativeExtras.Text`)

The system's own parts for a text selection that the app draws itself in Qt Quick: a style
that turns Qt's own edit menu and handles off (`Qt::ImhNoEditMenu | Qt::ImhNoTextHandles`) and
draws its handles, but wants the system's menu over the selection
([decision 0040](decisions/0040-system-edit-menu-for-qt-text.md)).

Status: new. The interface is covered by an automated test against a recording backend
(`tests/auto/texteditmenutest.cpp`). The menu itself has not been run on a device yet
(`tests/manual/text.md`).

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
| `show(item, rect, actions, selectedText)` | shows the menu pointing at `rect` in `item`'s coordinates. `actions`, in this order: `"cut"`, `"copy"`, `"paste"`, `"selectAll"`, `"lookUp"`, `"share"`, or `{ id, title }` of the app's own; `"lookUp"` and `"share"` also as `{ id, title }` to give the label. `selectedText` is what Look Up and Share get. Replaces a menu that is open. Returns false when nothing is shown (not supported, no item in a window, no action left) |
| `hide()` | closes it without a choice; `closed` follows |
| `triggered(action, text)` | the user chose `action`, its name or the app's id. For `"paste"` `text` is the pasteboard's text; empty for the others |
| `closed()` | the menu has gone, with a choice or without |

- The toolkit edits nothing: the app cuts, copies, selects and inserts in its own item.
- Cut, Copy, Paste and Select All are UIKit's own commands, with UIKit's labels and in the
  app's order, as Flutter's engine builds the menu (FlutterTextInputPlugin.mm,
  `editMenuInteraction:menuForConfiguration:suggestedActions:`). Paste is offered only when
  the pasteboard has text (`hasStrings`, which asks no permission).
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
