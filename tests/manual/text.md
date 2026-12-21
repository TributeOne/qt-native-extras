# Hand test: the system's edit menu and loupe over Qt's text (iPhone)

Build the gallery for iOS (`README.md`) and open its Text page. Note the iOS version.

- [ ] A long press on a word selects it and shows the system's menu above it: Cut, Copy, Paste (only with text on the pasteboard), Select All, Look Up, Share…, Uppercase, in the system's look and labels.
- [ ] Copy, then Paste on another selection: the text is replaced, and no "Allow Paste" question appears.
- [ ] Cut removes the word; Select All selects everything and shows the menu again.
- [ ] Look Up shows the dictionary for the word; Share shows the share sheet with it.
- [ ] Uppercase turns the selection into capitals. "Chosen: ..." names each choice.
- [ ] A tap beside the menu closes it; the field and the buttons below react to taps as before.
- [ ] With the keyboard up (tap into the field first), the menu works the same.
- [ ] A long press on the field while it has no focus: the keyboard comes up and this menu stays (no menu with Delete and Writing Tools replaces it; "Menu: ..." counts it open).

## Loupe (iOS 17 or later)

In the box below the field ("Drag in this box"):

- [ ] A drag in the box shows the system's loupe above the finger, with the text under it magnified, and the caret drawn by Qt in it.
- [ ] The loupe stays on the line of the caret: dragging up or down within a line does not move it; it jumps to the next line once the caret does, and only along the line does it follow the finger, as over a text field of the system.
- [ ] The loupe follows without lag behind the text it shows; the clock and the bar in the box keep changing inside the loupe as they do outside (Qt's frames come through).
- [ ] Lifting the finger hides the loupe with the system's animation.
- [ ] "Sweep the loupe" moves the loupe without a finger: the status line counts the moves, but no loupe is expected on the screen (UIKit shows it only under a touch).
- [ ] Look of the loupe: as over a text field of the system (size, place above the finger); note the iOS version (glass on iOS 26).

## Text size

At the top of the Text page: the line "Text size: ..." and the sample text below it. Change the
size in Settings > Display & Brightness > Text Size and come back to the app each time without
restarting it.

- [ ] Walk the slider through its seven steps, from the left end to the right; after each one the line reads, in this order:
  - [ ] `extraSmall, factor 0.824`
  - [ ] `small, factor 0.882`
  - [ ] `medium, factor 0.941`
  - [ ] `large, factor 1.000` (the system's default)
  - [ ] `extraLarge, factor 1.118`
  - [ ] `extraExtraLarge, factor 1.235`
  - [ ] `extraExtraExtraLarge, factor 1.353`
- [ ] The sample text grows and shrinks with each step ("Sample at ... px" is 17 times the factor).
- [ ] Set the text size back to the default: `large, factor 1.000` again. Note the iOS version.

The five accessibility steps (`accessibilityMedium` 1.647 to `accessibilityExtraExtraExtraLarge`
3.118) stay unchecked by this walk. To check them, turn on Settings > Accessibility > Display &
Text Size > Larger Text > Larger Accessibility Sizes and move that slider beyond the seven steps
above; at its right end the line reads `accessibilityExtraExtraExtraLarge, factor 3.118` and is
still on the screen. Note which of them were checked.
