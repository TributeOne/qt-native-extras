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

- [ ] iPhone: tap a field of the page so that the keyboard is up, open an alert from a button and answer it: no keyboard is left standing afterwards with no field focused (it may start to rise and goes down at once).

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
- [ ] Cancel: the box goes; the keyboard goes down for about a third of a second and is back for the page's field without an animation (known, docs/dialogs.md); the line says the keyboard's height again and the page's field takes what is typed.
- [ ] Then drag the page's list (or whatever on the page takes the keyboard down): the keyboard goes down and stays down; no keyboard is left standing with no field focused. Repeat a few times.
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

# Hand test: the sheet (iPhone with iOS 26 or later)

Open the gallery's Sheet page. Tick off on the device; note the device and the iOS version.
Backend Automatic unless said otherwise. A real finger: the runs so far sent their touches
from inside the app.

The sheet
- [ ] "A short list": the system's sheet comes up from the lower edge, with the system's grabber. It floats: a little free at both sides and at the bottom, large round corners, the page behind shows through its material and is dimmed. It is as high as its rows.
- [ ] "A long list": the sheet reaches up to the status bar, edge to edge, and its rows scroll under the title, which stays.
- [ ] "A form": title, a field and four buttons (Cancel, Rename, Discard, Save); the sheet is as high as they need.
- [ ] "Controls": a slider, a row of tiles and Close; the sheet is as high as they need.
- [ ] Open and close each several times, also quickly: it looks the same every time, nothing is cut at the lower edge, the rows keep clear of the grabber and of the home indicator.
- [ ] What is in a floating sheet is a little smaller than the same on the page (the system's scale), and sharp.

The drag rule
- [ ] Short list: a drag down anywhere on it moves the sheet; let go after a little: it springs back. A long or quick drag down sends it away ("swiped away").
- [ ] A tap on a row chooses it ("chose row ..."); a drag that begins on a row never chooses it.
- [ ] Long list at its beginning: a finger up scrolls the rows, the sheet stays; let go while moving: the rows run on (a flick).
- [ ] Long list scrolled: a finger down scrolls back, the sheet stays, also when the rows reach their beginning under the finger. Lift, then drag down again from the beginning: now the sheet moves.
- [ ] A drag on the grabber and on the dim beside the sheet moves the sheet, whatever the rows do.
- [ ] "Controls": the slider follows a finger sideways, the tiles scroll sideways and run on after a flick; the sheet does not move under either. A drag down that begins on the slider or on a tile moves the sheet.
- [ ] Two fingers: rest one finger on the title of the long list and scroll the rows with another; lift the first while the second still scrolls: the rows keep scrolling, the sheet stays.
- [ ] No drag leaves a row lit, moves both the rows and the sheet, or leaves the rows out of place.
- [ ] A tap beside the sheet sends it away ("closed by a press beside the sheet").

Held open
- [ ] Switch "A person may send it away" off, open the form: a drag down gives a little and springs back, a tap beside it does nothing; "Cancel" closes it.
- [ ] "Save" in the form holds the sheet for 2 s (the buttons are off) and then closes it; during the 2 s it cannot be swiped away, before and after it can.

Closing while a finger is on it
- [ ] Open the form, switch "Close the sheet 3 s after "Discard" is asked" on, "Discard", "Keep", then drag the sheet half down and hold it until the 3 s are over: the sheet goes when the finger lets go, whether it is let go downward or pushed back up; nothing stays on the screen, the page reacts to taps, and the next sheet opens whole.
- [ ] Tap "A short list" and, as fast as possible, a row: the sheet that just came up goes again, and the page is as before.
- [ ] Choose a row and tap "A form" at once, while the list still goes down: the form comes up whole when the list has gone.
- [ ] In the form, "Discard" with the 3 s switch on, "Keep", close the sheet with "Cancel" and tap "A form" and "Rename" as fast as possible: whatever was opened last shows and stays; nothing disappears by itself.
- [ ] Swipe a sheet five times half down and let it spring back, then leave it open for a minute: nothing in it moves or flickers (its place is looked at four times a second, not more).

The keyboard
- [ ] Tap the form's field: the keyboard comes, the sheet grows upward by it, title, field and buttons stay above the keyboard; the page behind does not move.
- [ ] Type; a long press shows the system's loupe at the finger; a double tap selects a word and the system's edit menu appears at it (in the floating sheet: not shifted, not at another size).
- [ ] The keyboard goes (Return): the sheet is as it was.
- [ ] Tap "A field of the page" so that the keyboard is up, then open the form: the sheet comes up whole, and the keyboard follows the field that has the keys.
- [ ] With the page's field holding the keyboard, open the form, tap its field, type, close the sheet: the page's field has the keys again; then take the keyboard down on the page (a drag on its list): it goes down and stays down.

Content that changes
- [ ] "Add rows while open" in the short list: the sheet grows with each row, floating, and becomes full when they no longer fit; "Remove rows": back.
- [ ] Watch the title and the first rows while rows are added and removed, also on the step between floating and full: they keep their place on the sheet and their shape, nothing is stretched or squeezed on the way. The new rows are there at once and the sheet's lower edge uncovers them as it grows; when rows are removed, bare sheet shows below the last row until the edge has come up (a limit, `docs/dialogs.md`).
- [ ] Drag the short list upward beyond its height (the sheet gives a little and gets higher) and let go: the rows stay on the sheet while the edge springs back, without a jump down at the lift. Three times, also with the long list and with the form.
- [ ] The same on the form with the keyboard up.
- [ ] An item at the lower edge: the gallery's sheets have none, all of them hang from the top. In an app's sheet with a footer anchored to its lower edge, the footer jumps to its last place at the lift and when rows come or go, while the edge follows (the same limit); a footer below the content in the flow does not.

A box and an alert over the sheet
- [ ] "Rename" in the form opens a glass box over the sheet; type, Cancel: the sheet's field has the keyboard again and takes what is typed.
- [ ] The sheet closes under the box: with the 3 s switch on, "Discard", "Keep", then "Rename" within the 3 s: sheet and box go together, nothing stays on the screen, and the page has the keys (tap "A field of the page" and type).
- [ ] "Discard" opens the system's alert over the sheet; "Keep": the sheet is as before. Close the sheet from the app while the alert is up (the 3 s switch): both go, "the alert went without a button".

Looks
- [ ] System appearance dark, then light: open each sheet. The material follows; the rows are readable in both.
- [ ] Rotate to landscape with a sheet open: the system shows it over the full screen; the rows are laid out for it and scroll; back to portrait: as before.

VoiceOver
- [ ] With VoiceOver on, open the short list: the focus rectangle lies exactly on each row (not shifted, not at another size), also with the keyboard up in the form.
- [ ] Swiping right goes through the sheet's elements only; the grabber is the system's element.
- [ ] "Add rows while open": the new rows can be reached at once; "Remove rows": the removed ones are gone from the order. The same in the glass box with its line "A playlist needs a name.".
- [ ] The escape gesture (a two-finger Z) sends the sheet away where a person may ("closed by a press beside the sheet"), and does nothing with "A person may send it away" off.
- [ ] After the sheet closed, the focus is on the page again.

Other paths
- [ ] Backend Qt Quick: a plain pane in the app's style at the window's lower edge, no grabber, the same rows; it comes and goes at once; a tap beside it closes it; it does not move under a drag.
- [ ] Open a sheet, send the app to the background and bring it back: the sheet is still open.
- [ ] Device log: no "Sheet:" warning in any of the above.

iOS before 26, and the simulator of such a system
- [ ] The page says the system's sheet is not available; Automatic and Native open nothing, Qt Quick opens the pane.
