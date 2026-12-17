# Hand test: the system's edit menu and loupe over Qt's text (iPhone)

Build the gallery for iOS (`README.md`) and open its Text page. Note the iOS version.

- [ ] With the field already focused, a long press on a word selects it and shows the system's menu above it: Cut, Copy, Paste (only with text on the pasteboard), Select All, Look Up, Share…, Uppercase, in the system's look and labels.
- [ ] Copy, then Paste on another selection: the text is replaced, and no "Allow Paste" question appears.
- [ ] Cut removes the word; Select All selects everything and shows the menu again.
- [ ] Look Up shows the dictionary for the word; Share shows the share sheet with it.
- [ ] Uppercase turns the selection into capitals. "Chosen: ..." names each choice.
- [ ] A tap beside the menu closes it; the field and the buttons below react to taps as before.
- [ ] With the keyboard up (tap into the field first), the menu works the same.
- [ ] Known issue (docs/text.md): a long press on the field while it has no focus shows the system's menu for Qt's own text (with Delete, Writing Tools) instead; "Menu: ..." counts ours as closed.

## Loupe (iOS 17 or later)

In the box below the field ("Drag in this box"):

- [ ] A drag in the box shows the system's loupe above the finger, with the text under it magnified, and the caret drawn by Qt in it.
- [ ] The loupe stays on the line of the caret: dragging up or down within a line does not move it; it jumps to the next line once the caret does, and only along the line does it follow the finger, as over a text field of the system.
- [ ] The loupe follows without lag behind the text it shows; the clock and the bar in the box keep changing inside the loupe as they do outside (Qt's frames come through).
- [ ] Lifting the finger hides the loupe with the system's animation.
- [ ] "Sweep the loupe" moves the loupe without a finger: the status line counts the moves, but no loupe is expected on the screen (UIKit shows it only under a touch).
- [ ] Look of the loupe: as over a text field of the system (size, place above the finger); note the iOS version (glass on iOS 26).
