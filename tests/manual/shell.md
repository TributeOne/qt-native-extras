# Hand test: the shell's native backend (iPhone, iOS 26 or later)

Build and install the gallery (`README.md`, iOS). Tick off on the device; note the iOS
version and the device.

Start page
- [ ] The system's tab bar (Gallery, Search) and navigation bar (title "NativeExtras") show; no second set of bars drawn by Qt.
- [ ] The first row starts below the navigation bar, the last row can be scrolled above the tab bar, rows scroll under the glass.
- [ ] 120 Hz while scrolling on a ProMotion device (the Scroll physics page shows the frame rate in its top right corner).

Navigation
- [ ] A row tap pushes a page; the title moves in with the page, the back button fades in.
- [ ] The back button pops; the title moves out with the page.
- [ ] A back swipe from the left edge: the titles follow the finger; given up, they go back; completed, the bar shows the page below.
- [ ] A back button tap during a back swipe pops one page, not two.
- [ ] Several levels deep (Navigation page), back several times, also quickly.
- [ ] A page of controls (Tabs and navigation bar, Accessory bar, Media) swipes back from the left edge like a list page; a tap on a control at the left edge still works.

Tabs and navigation bar
- [ ] The trailing actions show (a plus symbol and "Info"), a tap counts on the page, the disabled one is dimmed.
- [ ] Editing the title field changes the bar's title while typing.
- [ ] Backend: Qt Quick replaces the bars with Qt Quick Controls at once, Native brings the system's bars back; the page keeps its place.
- [ ] Touches beside the bars reach the Qt content; touches on the bars do not.

Search
- [ ] The search tab brings up the system's search field and the keyboard; the text shows live on the page and filters the items.
- [ ] The list is not covered by the field or the keyboard (insets).
- [ ] Cancel ends the search, clears the text and returns to the tab before.

Accessory bar
- [ ] The switch shows and hides the bar above the tab bar; the content's bottom inset follows.
- [ ] Title and subtitle change while typing; the flag button toggles its symbol and counts; a tap beside the button counts as a tap on the bar.

Other
- [ ] Rotate, send to the background and return: the bars stay on top and in place.
- [ ] Light and dark appearance: bars and content agree, also when the system switches while the app runs (start page and pushed pages).
- [ ] VoiceOver: order navigation bar, content, accessory bar, tab bar; the escape gesture goes back.
- [ ] Media page: the test tone plays; lock screen and Control Center show it.
