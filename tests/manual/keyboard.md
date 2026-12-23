# Hand test: the keyboard's inset (iPhone; then the simulator and an iPad)

Build and install the gallery (`README.md`, iOS) and open its Keyboard page. Tick off on
the device; note the iOS version and the device. The scenario `keyboard`
(`tools/run-scenarios-ios.sh`) covers the end states; this list is about the movement.

Qt's window scroll off (the page's default: the switch "Let Qt move the window" is off)
- [ ] Tap the field on the keyboard: the bar rises with the keyboard, frame by frame, with no gap between them and without covering them; the window, the navigation bar and the status bar stay where they are; no black area anywhere.
- [ ] The values line ends at an inset equal to the keyboard's height above the window's bottom, visible true, animation about 250 ms.
- [ ] Keyboard hidden (Return or tap outside, if the app hides it): the bar goes down with the keyboard and comes to rest above the tab bar.
- [ ] Switch between the two fields, and between the keyboard and the emoji keyboard: the bar follows the keyboard's height changes without jumping.
- [ ] The top field: nothing moves, the inset still shows the keyboard's height.
- [ ] Rotate to landscape and back with the keyboard up: the bar ends on the keyboard.
- [ ] Device log: no "Keyboard: Qt moved the window" warning.

Qt's window scroll on (switch on, keyboard hidden first)
- [ ] Tap the field on the keyboard: Qt moves the window up as before; the bar stays on the keyboard (the inset does not change by the move).
- [ ] Switch it off while the keyboard is up: the window stays moved until the keyboard hides, and does not move again on the next tap.

Whose keyboard it is (Glass box page and the Search tab)
- [ ] Glass box page, "A field of the page" has the keyboard: the line under it says an inset of the keyboard's height. Open the box, type in its field, close it: inset 0 while the box's field has the keyboard, the keyboard's height again afterwards (`tests/manual/dialogs.md` has the steps).
- [ ] Native shell, Search tab: the system's field has the keyboard. The results are padded by the shell's inset alone: the last row stands on the keyboard, neither covered by it nor lifted by twice its height.
- [ ] From a field of a page straight to the Search tab's field and back: the same, without a row jumping.

iPad
- [ ] A floating keyboard: inset 0, the bar stays at the bottom.
- [ ] A docked keyboard: as on the iPhone.
