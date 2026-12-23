# Hand test: the shell's native backend (iPhone, iOS 26 or later)

Build and install the gallery (`README.md`, iOS). Tick off on the device; note the iOS
version and the device. Run it on iOS 26 and on iOS 27 or later: the scroll edge effect
is made differently on the two (drawn by Qt Quick on iOS 26, the system's from iOS 27
on), everything else is the same code.

Start page
- [ ] The system's tab bar (Gallery, Search) and navigation bar (title "NativeExtras") show; no second set of bars drawn by Qt.
- [ ] The first row starts below the navigation bar, the last row can be scrolled above the tab bar, rows scroll under the glass.
- [ ] 120 Hz while scrolling on a ProMotion device (the Scroll physics page shows the frame rate in its top right corner).

Scroll edge effect (first with the default, Automatic: on iOS 26 it must look like Soft, on iOS 27 or later like Hard; then with Soft and with Hard chosen on the Tabs and navigation bar page. "The effect" at the top is a blur that fades out downwards with Soft, and a bar surface with a uniform blur and a hairline at its lower edge with Hard; at the bottom it is the fading blur with both.)
- [ ] Scroll physics page at its top: the first row is sharp, nothing is blurred under the navigation bar; the rows under the tab bar are blurred and faded.
- [ ] Scrolled a little: the rows under the status bar and the navigation bar are blurred and faded, the clock and the title stay readable; the effect comes in within the first few points and does not pop.
- [ ] Scrolled to the end: the last row is sharp above the tab bar, no effect at the bottom.
- [ ] Start page (short list): no effect at either end.
- [ ] Push from a scrolled page, pop and back swipe (Navigation page, some levels deep and scrolled): the effect goes with the page that is covered or uncovered, follows the finger, and nothing jumps when the transition ends.
- [ ] Search tab: results scrolled under the title and under the search field are blurred, with the keyboard up and after it is gone.
- [ ] Accessory bar shown: the rows under it are blurred; hidden again: the effect ends at the tab bar.
- [ ] Light and dark appearance; landscape (rotate while scrolled).
- [ ] Hard next to the system's Settings app on iOS 27 (a scrolled page with a back button): same surface height, same hairline, nothing at rest in both.
- [ ] iOS 26 only (drawn effect): Soft and Hard next to the same pages on a phone with iOS 27: the band ends at the same height, the hairline is on the bar's lower edge; the blurred text is a little darker than on iOS 27 (known difference).
- [ ] iOS 26 only: Search tab (its list has no background of its own): no sharp text shows through the blur. Dark appearance: the hairline is visible, the blur has no light fringe.
- [ ] iOS 26 only, dark appearance, Soft and Hard: a list moved slowly back and forth under the finger (Navigation page, Page 1): the bands under the bars and above the tab bar do not flicker; no lighter stripe comes and goes across the width.
- [ ] iOS 26 only: frame rate while scrolling near the top of the Scroll physics page with Soft and with Hard equals the rate with None.
- [ ] iOS 26 only, Reduce Transparency on (Settings, Accessibility, Display & Text Size; switch it while the gallery runs on a scrolled Scroll physics page, then return to it): no blur at either end. Soft: the area of the status bar and the navigation bar is the window's color, opaque, and fades out just below the bar; Hard: the same area ends with the hairline at the bar's lower edge. No row text is readable under the clock, the title or the tab bar. At the list's top there is still nothing. Light and dark appearance. Off again: the blur is back, without restarting.
- [ ] iOS 26 only, Increase Contrast on (same place), also while the gallery runs: a clearly visible line at the navigation bar's lower edge with Soft and with Hard, in light and dark appearance, none above the tab bar. Both settings on: the opaque band with the line. Next to a system app (Settings, a scrolled page) with the same settings: note how far the two looks are apart.
- [ ] iOS 27 with the same two settings: the effect is the system's and changes with them by itself; nothing drawn by Qt appears.
- [ ] Hard: the surface comes and goes at the list's top without the rest of the bar jumping, also after a bounce at the top.
- [ ] Switching between Automatic, Soft, Hard and None on the Tabs and navigation bar page, then back to a scrolled page: the look has changed, in the other tab too. None: rows are sharp under all bars.
- [ ] Backend Qt Quick (Tabs and navigation bar page): no effect, opaque bars; back to Native: the effect is back, in the look chosen before.
- [ ] 120 Hz while scrolling near the top of the Scroll physics page, where the effect changes, and in the middle of the list.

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
- [ ] VoiceOver's scroll (the track list page, native bars; then an app or page without native bars that calls `NativeExtras::setAccessibleScrollEnabled(true)`): put the cursor on a row and swipe UP with three fingers: the list goes further DOWN by a page, the row that was cut off at the lower bar is the first one below the upper bar, VoiceOver says the rows ("Rows 9 to 16 of 400") and its cursor is on the first of them. Swipe down with three fingers: back by a page. If the directions are the other way round, note it: the mapping was decided from documents, not on a device (decision 0049).
- [ ] At the list's end a further swipe up makes VoiceOver's sound for an end and nothing moves; the same at the beginning with a swipe down. A swipe sideways with three fingers on a row: the sound, nothing moves.
- [ ] After a page, swipe right with one finger through the rows: every row of the new page is reached in order, none is missing. In an app that also calls `NativeExtras::setAccessibleRowsEnabled(true)` the same holds after the list was scrolled in any other way (leave VoiceOver's screen curtain off, scroll with three fingers several pages down and up, then swipe right through the rows); without that call rows are missing, which is Qt's fault (decision 0050).
- [ ] Rows taller than the screen (a long text as one row): three fingers up pages through the row, VoiceOver tells a new place after each page ("Page 2 of 5", then percent where a page repeats) and makes its sound only at the list's end.
- [ ] An item with a scroll handler of the app (`Accessible.onScrollDownAction`) inside a list: with the cursor on it, three fingers up run the handler and the list stays; on a row beside it the list pages.
- [ ] The same three steps on a list in a `Sheet` (the gallery's long list) and on a list in a `GlassBox`.
- [ ] With the cursor on something outside every list (a title): three fingers up: the sound, nothing moves.
