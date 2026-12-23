# Hand test: the system's alerts (iPhone, Mac)

Build and install the gallery (`README.md`) and open its Alerts page. Tick off on the device;
note the system and its version. Backend Automatic unless said otherwise.

iPhone
- [ ] "Ask before deleting": the system's alert with title and text, Cancel and a red Delete. Delete: "Last answer: Delete". Again with Cancel: "Last answer: Cancel".
- [ ] "Tell something": an alert with a title and OK only; OK closes it.
- [ ] "Offer ways": an action sheet from the bottom, the two ways above, Cancel apart. A tap above the sheet closes it: "Cancel".
- [ ] While an alert is open, nothing on the page reacts to a tap.
- [ ] Backend Qt Quick: the three come as Qt Quick dialogs; the action sheet at the bottom with Cancel last. Back to Automatic: the system's again from the next opening.
- [ ] VoiceOver reads the title, the text and the buttons of the system's alert.

Mac
- [ ] "Ask before deleting": a sheet on the gallery's window, Delete marked as destructive and rightmost; Return does nothing to it, Escape chooses Cancel.
- [ ] "Tell something": Return chooses OK.
- [ ] "Offer ways": an alert with the three buttons; Escape chooses Cancel.
- [ ] Backend Qt Quick: Qt Quick dialogs; Escape chooses Cancel.

# Hand test: the glass box (iPhone with iOS 26 or later)

Open the gallery's Glass box page. Tick off on the device; note the device and the iOS
version. Backend Automatic unless said otherwise. A real finger and the system's keyboard:
the automated tests and the runs inside an app inject their touches inside Qt.

The box
- [ ] "Name a playlist": a box of the system's glass in the middle of the screen, as wide as a system alert (compare with "Ask before deleting" on the Alerts page), with rounded corners; the page behind is dimmed and shows through the glass at its edges. It comes as an alert comes: it fades in and settles from slightly larger.
- [ ] The field has the focus and the keyboard comes with the box; the box stands in the middle of the room above the keyboard.
- [ ] The page behind does not move while the keyboard comes or goes (watch the page's buttons and the tab bar's place).
- [ ] Type a name with the system's keys; Return or Save: the box fades out, the keyboard goes, "Last result: saved as ...".
- [ ] Save with an empty field: the line "A playlist needs a name." appears under the field, the box grows by it and stays in the middle; the buttons stay at its lower edge.
- [ ] Cancel: "Last result: cancelled". Open it again, five or six times, also quickly one after the other: title, field and both buttons are there every time, the buttons at the box's lower edge.
- [ ] A tap beside the box closes it ("closed by a press beside the box"). With the switch "A press beside the box closes it" off, the box stays ("a press beside the box, which stays").
- [ ] Nothing on the page behind reacts to a tap while the box is open.
- [ ] Open the box and tap Cancel, then "Name a playlist" again at once, while the first box still fades: the second box is whole.

Text in the box
- [ ] A long press in the field: the system's loupe over the text, at the finger.
- [ ] A double tap on a word selects it; the system's edit menu appears at the selection, and Paste, Copy and Cut work.
- [ ] Drag the selection handles: they follow the finger exactly (not shifted by the box's place).

The long form
- [ ] Switch "A long form, which scrolls" on, open the box: it is as high as the room between the status bar and the keyboard allows, 16 from each; the lines scroll under a finger, the title and the buttons stay.
- [ ] Switch the long form off again.

Looks
- [ ] System appearance dark, then light (Control Center): open the box in each. The glass follows the system's appearance; text and field are readable on it in both.
- [ ] Larger system text (Settings > Display & Brightness > Text Size), if the gallery's style follows it: the box keeps its width, the form grows downward.

An alert over the box
- [ ] "Discard" in the box: the system's alert lies over the box. "Keep": the alert goes, the box is as before and its field has the keyboard again ("kept"). "Discard": alert and box go ("discarded").
- [ ] Switch "Close the box 3 s after "Discard" is asked" on; "Discard", and leave the alert alone: after 3 s the box and the alert go together, nothing stays on the screen, the page reacts to taps again, and the result is "the alert went without a button".
- [ ] After that, "Name a playlist" opens a whole box again, and "Ask before deleting" on the Alerts page shows its alert.

The keyboard of the page and of the box
- [ ] Tap "A field of the page": the keyboard comes, the line says an inset of the keyboard's height. "Name a playlist" with the keyboard up: the box opens above the keyboard, which stays; the line says inset 0, visible true. Type in the box's field.
- [ ] Cancel: the box goes, the keyboard stays for the page's field, and the line says the keyboard's height again; nothing jumps on the way.
- [ ] The same with the box closed by a tap beside it.

Rotation
- [ ] Rotate to landscape with the box open and the keyboard up: the box is in the middle of the room above the keyboard, the form scrolls if it does not fit; back to portrait: as before.
- [ ] The long form in landscape with the keyboard up: the box keeps a height of at least 44 and nothing in the device log speaks of constraints that cannot be satisfied.

VoiceOver
- [ ] With VoiceOver on, open the box: the focus rectangle lies exactly on the title, the field and the buttons (not shifted by the box's place), also after the keyboard moved the box.
- [ ] Swiping right goes through the box's elements only; nothing of the page behind is reached.
- [ ] The escape gesture (a two-finger Z) counts as a press beside the box.
- [ ] After the box closed, the focus is on the page again.

Other paths
- [ ] Backend Qt Quick: a plain pane in the app's style in the middle of the window, no glass, the same form; it comes and goes at once; a tap beside it closes it.
- [ ] Open the box, send the app to the background and bring it back: the box is still open, the field still has the keyboard.
- [ ] Device log: no "GlassBox:" warning in any of the above.

iOS before 26, and the simulator of such a system
- [ ] The page says the system's glass box is not available; Automatic and Native open nothing ("no box on this system with this backend"), Qt Quick opens the pane.
