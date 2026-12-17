# Hand test: the system's menus (Mac, iPhone)

Build the gallery for macOS or iOS (`README.md`) and open its Menus page. Note the system's
version. Backend Automatic unless said otherwise.

## Both

- [ ] "Open the menu": the system's menu at the button, with Edit, "Opened 1 times", a check entry, a separator, a disabled entry, the submenu "Move to", a separator and Delete; no hidden entry.
- [ ] The second opening says "Opened 2 times".
- [ ] "Keep on this device": chosen, it shows a check mark at the next opening.
- [ ] "Show the hidden entry" on: the hidden entry is in the menu at the next opening; off: it is gone again.
- [ ] Choosing an entry, also Top or Bottom in "Move to": "Chosen: ..." names it.
- [ ] Backend Qt Quick: the Menu of Qt Quick Controls, the same entries. Back to Automatic: the system's menu from the next opening.

## Mac

- [ ] Escape or a click beside the menu closes it without a choice.

## iPhone (iOS 17.4 or later)

- [ ] The menu opens below or above the button, as the menu of a UIKit button does; Edit shows a pencil, Delete a trash can, and Delete is red.
- [ ] A tap beside the menu closes it without a choice; the next tap on the button opens it again.
- [ ] Scroll the page a little (when it scrolls) and open the menu: it opens at the button's new place.
- [ ] With VoiceOver on: the menu's entries are read out and can be chosen.
