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
