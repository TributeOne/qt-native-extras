# The app shell (`NativeExtras.Shell`)

The shell is what surrounds an app's pages: a tab bar, a navigation bar per tab, a search
tab and an accessory bar above the tab bar. An app describes it once in QML; one of two
backends shows it:

- **Native**: the system's own bars over the Qt content. Today: iOS 26 or later.
- **Qt Quick**: plain Qt Quick Controls. Everywhere, and selectable on iOS.

Status: the automated tests and the Qt Quick backend (macOS, iOS 17 simulator) were run.
The native backend passed its hand test (`tests/manual/shell.md`) on an iPhone with
iOS 26.7 and on one with iOS 27.2.

## Interface

```qml
import QtQuick
import NativeExtras.Navigation
import NativeExtras.Shell

Window {
    visible: true
    // the content extends under the status bar and the home indicator or gesture bar
    flags: Qt.platform.os === "ios" || Qt.platform.os === "android"
           ? Qt.Window | Qt.ExpandedClientAreaHint : Qt.Window

    AppShell {
        id: shell

        anchors.fill: parent
        backend: AppShell.Automatic

        accessory: ShellAccessory {
            title: "Title"
            subtitle: "Subtitle"
            image: "qrc:/images/cover.png"
            actions: [
                ShellAction { text: qsTr("Play"); icon.name: "play.fill"; onTriggered: player.toggle() }
            ]
            onTapped: player.open()
        }

        ShellTab {
            title: qsTr("Home")
            icon.name: "house"

            PageNavigator { initialPage: homePage }
        }
        ShellTab {
            id: searchTab

            title: qsTr("Search")
            role: ShellTab.Search
            onSearchTextChanged: results.filter(searchText)
        }
    }
}
```

A page says what its navigation bar shows with attached properties on its root item, and
takes the space the bars cover from the shell:

```qml
ListView {
    topMargin: AppShell.topInset
    bottomMargin: AppShell.bottomInset

    NavigationBar.title: qsTr("Details")
    NavigationBar.trailingActions: [
        ShellAction { text: qsTr("Add"); icon.name: "plus"; onTriggered: model.add() }
    ]
}
```

The app never tells the bars to push, pop or move. The shell follows each tab's
`PageNavigator`: it takes over the pages on every push and pop, reads their
`NavigationBar` properties (and follows later changes), and with the native backend moves
the bar's titles with the pages on every frame of a transition or back swipe. A tap on the
bar's back button pops the navigator, unless the page has `PageNavigator.canPop: false`.

A page may set its `NavigationBar` properties at any time, also for the first time after
it was pushed (a title that comes with a network reply, set from a handler with
`page.NavigationBar.title = ...`): the bar follows.

The margins are all a list needs. The insets reach a page after its first layout (the
bars report them once they are shown, and a page learns them when it is put into its
tab), and they change later: with the search field and the keyboard, with the accessory
bar, on rotation, with another backend. A `Flickable` keeps its `contentY` when a margin
grows, which would leave a list that rests at its top with its first rows under the bars.
So the shell keeps such a list where it rests: when the margins of a page's list change
while it is at its top, it is at its top afterwards, and likewise at its end (the last
row stays above the accessory bar or the keyboard that came up). This holds for every
page of a tab, covered pages and tabs that are not shown included, with both backends
and whether or not there is a scroll edge effect. A list that was scrolled somewhere else
keeps its place, and a list that is moving (under a finger or in a fling) is not touched.
Lists with a `PlatformScroller` did this for their top before and behave as they did.
The list is found as for the [scroll edge effect](#scroll-edge-effect): the page itself
if it is a `Flickable`, else the first `Flickable` among its descendants that is not
hidden, looked up when the shell takes the page over and again when its tab is shown; a
list that a page creates later is not known before that. A list that is first seen
resting exactly where its top would be without a top margin counts as resting at its
top.

### Types

| Type | Properties, signals |
|---|---|
| `AppShell` (Item) | `backend`: `AppShell.Automatic` (default), `Native`, `QtQuick`. `activeBackend` (read-only): `Native` or `QtQuick`. `nativeAvailable` (read-only). `tabs` (read-only list of the `ShellTab` children, in their order). `currentIndex`. `accessory`: a `ShellAccessory` or null. `topInset`, `bottomInset` (read-only): what the bars cover of the current tab. `scrollEdgeEffect`: `AppShell.AutomaticEdgeEffect` (default), `SoftEdgeEffect`, `HardEdgeEffect`, `NoEdgeEffect`; see [Scroll edge effect](#scroll-edge-effect). Attached to any item inside a tab: `AppShell.topInset`, `AppShell.bottomInset` |
| `ShellTab` (Item) | `title`. `icon.name`, `icon.source`. `role`: `ShellTab.Standard` (default) or `ShellTab.Search`. `searchText` (read-only): the search field's text, live, `""` when the search ends. `navigator`: the tab's `PageNavigator`; the first one among the children unless set. `topInset`, `bottomInset` (read-only). The children are the tab's content |
| `NavigationBar` (attached to a page's root item) | `NavigationBar.title`. `NavigationBar.trailingActions`: list of `ShellAction`, the first one outermost. Both may be set after the push |
| `ShellAction` | `text`. `icon.name`, `icon.source`. `enabled`. `trigger()`. Signal `triggered()` |
| `ShellAccessory` | `title`, `subtitle`, `image` (URL), `actions` (list of `ShellAction`), `visible`. Signal `tapped()` |

Notes:

- `icon.name` is a system symbol: an SF Symbol name with the native iOS backend, a theme
  icon name with Qt Quick Controls. `icon.source` is an image, used where the name gives
  no icon. A bar button shows its icon if it has one, else its text; the text is also the
  accessibility label.
- A tab's first page without a `NavigationBar.title` shows the tab's title. A tab without
  a navigator shows its title and no back button.
- The content of every tab fills the whole shell; the bars lie over it. Insets are per
  tab: the search tab's include its search field and, with the native backend, the
  keyboard.
- Everything can change while the app runs: tabs (add or remove `ShellTab` children),
  titles, icons, actions, the accessory, the backend.
- No large titles, no leading actions, no custom title view: nothing has needed them yet.

## The two backends

| | Native (iOS 26 or later) | Qt Quick |
|---|---|---|
| Tab bar | `UITabBarController` with `UITab`s | `TabBar` |
| Navigation bar | one standalone `UINavigationBar` per tab; titles and buttons move with Qt's pages | `ToolBar` with a back button, the title and `ToolButton`s; changes at once |
| Search tab | `UISearchTab` with a `UISearchController`: the system's field and keyboard come up with the tab, Cancel returns to the tab before | an ordinary tab; a `TextField` in the tool bar while the tab shows its first page |
| Accessory | `UITabAccessory` (`bottomAccessory`), drawn in the system's glass | a row above the tab bar |
| Look | the system's (Liquid Glass) | the application's Qt Quick Controls style and palette; no imitation of a native look, no blur |
| Scroll edge effect | the system's over the Qt content on iOS 27 or later; drawn by Qt Quick on iOS 26 | none: the bars are opaque |
| Insets | from UIKit's safe area, the accessory, the search field and the keyboard | the bars' heights; they pad for the window's safe area |

`backend: AppShell.Native` on a system without native bars uses the Qt Quick backend;
`activeBackend` says which one runs. Switching the backend at run time is supported: the
old bars go, a running search ends (`searchText` becomes `""`), the insets are reported
anew.

The backends implement one private C++ interface (`shellbackend_p.h`): the shell tells a
backend the tabs, each tab's bar entries, the transition values and the accessory; the
backend reports tab selections, back taps, the search text and the insets, and says which
of the system's accessibility settings the drawn scroll edge effect has to follow. A third
implementation, without bars, is the test backend of `tests/auto`.

## Scroll edge effect

The native bars are transparent glass, and the pages scroll under them. Without anything
in between, list text runs through the clock, the page title and the tab bar. UIKit apps
get a scroll edge effect there, which keeps the bars readable. The shell shows that
effect over the Qt content: the system's own on iOS 27 or later, and one drawn by Qt
Quick in its place on iOS 26, where the system's does not work over Qt content.

| | iOS 26 | iOS 27 or later |
|---|---|---|
| Who makes the effect | Qt Quick (`ScrollEdgeBlur.qml`), an imitation | the system (`UIScrollEdgeEffect`) |
| `SoftEdgeEffect`, `HardEdgeEffect` | both | both |
| `AutomaticEdgeEffect` | soft | hard |
| Tested on | iPhone 16, iOS 26.7.2 | iPhone 15 Pro Max, iOS 27.2.1 |

The rule is in one place, `IosShellBackend::scrollEdgeEffect()` in
`shellbackend_ios.mm`.

- **When it applies.** Only with the native backend (iOS 26 or later), at the top (status
  bar and navigation bar) and at the bottom (tab bar, accessory bar, the search tab's
  field), and only while content actually lies under the bars at that end: a list resting
  at its top has no effect at the top, as in a UIKit app. The Qt Quick backend has opaque
  bars and no effect.
- **What an app does for it: nothing.** The shell follows the scrolling of each tab's top
  page: the page itself if it is a `Flickable` (`ListView`, `GridView`, ...), else the
  first visible `Flickable` among its descendants, looked up when the page becomes the
  top page or its tab is shown. It compares where the content begins and ends with the
  tab's insets, so the page only needs the margins it has anyway
  (`topMargin: AppShell.topInset`, `bottomMargin: AppShell.bottomInset`). A page without
  a `Flickable` scrolls nothing under the bars and gets no effect.
- **Choosing the look.** `AppShell.scrollEdgeEffect`, for the whole shell, also while the
  app runs (an app can leave the choice to its user):

  | Value | Under the status bar and the navigation bar |
  |---|---|
  | `AppShell.AutomaticEdgeEffect` (default) | what the running system's own apps show: `SoftEdgeEffect` on iOS 26, `HardEdgeEffect` on iOS 27 or later |
  | `AppShell.SoftEdgeEffect` | the content is blurred and faded towards the screen edge (on iOS 27: `UIScrollEdgeEffect.Style.soft`) |
  | `AppShell.HardEdgeEffect` | the look of iOS 27: the bars stand on a surface of their own with a uniform blur and a hairline at its lower edge (on iOS 27: `UIScrollEdgeEffect.Style.hard`) |
  | `AppShell.NoEdgeEffect` | nothing: the content stays sharp under the bars |

  Both looks are available on every system the native backend runs on. Under the bottom
  bars the effect is the soft one for all three: the system's apps keep it under the
  floating tab bar on iOS 27 too, and the hard style puts a band with a line behind the
  tab bar. There is no setting per page or per tab and nothing to tune. On iOS 27 blur,
  fade and height are the system's and follow its appearance and accessibility settings;
  on iOS 26 they are the shell's, which follows Reduce Transparency and Increase Contrast
  by rules of its own (see "The effect drawn by Qt Quick" below).
- **Page transitions.** UIKit gives every page its own effect, which moves with the page.
  Here one band per tab spans the width, so during a push, a pop or a back swipe it goes
  from the state of the page below to the state of the top page in step with how far the
  top page covers the other, also under the finger. With a scrolled page below and a top
  page at its top the band fades out as the top page comes in; the part of the lower page
  that is still visible keeps a weaker effect meanwhile. The system's hard surface has no
  weaker state: it stays until the band's state reaches that of a page at its top. The
  drawn effect blurs both pages where they are, since it captures the tab as it is shown,
  and fades as a whole, hairline included.
- **Cost on iOS 27.** Qt renders nothing extra: no offscreen pass, no shader. The blur is
  made by the system's compositor from what is on screen behind it, as for the bars'
  glass. On Qt's side a scroll step costs a few property reads while the content's begin
  or end is within 64 logical pixels of a bar (`ScrollEdgeTracker`), and nothing is
  reported beyond that, so a long list in full flight does not talk to UIKit at all. The
  frame rate with the effect has not been measured on a device yet.
- **Cost on iOS 26.** While content is under the bars at an end, the strip of the tab
  under those bars is rendered a second time into a texture and blurred (three passes
  of the shell's own shaders over a texture of one texel per 4 x 4 logical pixels) on
  every frame that changes. An end with nothing under it, `NoEdgeEffect` and the Qt
  Quick backend cost nothing: nothing is captured, and without the effect the item does
  not exist. Measured on an iPhone 16 (60 Hz, iOS 26.7.2) on the Scroll physics page
  while the list moved under both bars, with the blur the effect had first
  (`MultiEffect`): 60 fps with None, Soft and Hard. Not measured again with the shell's
  own shaders, and not on a 120 Hz device with iOS 26. The app needs nothing for it at
  run time; building the module needs Qt Shader Tools.

### The system's effect (iOS 27 or later)

UIKit shows the effect for a `UIScrollView` under bars, and Qt's content is
a Metal layer. So each tab's view controller has a scroll view of its own over the Qt
view: empty, clear and not touchable, registered as the view controller's content scroll
view, with the navigation bar as the element of its top edge
(`UIScrollEdgeElementContainerInteraction`), or the titles while the bar has no button. The shell reports how far Qt's content
reaches under the bars at each end, and the scroll view is scrolled that far from the
matching end of its empty content. Found on an iPhone 15 Pro Max with iOS 27.2.1:

- The effect samples what is behind it, so it blurs Qt's content.
- The style must be set explicitly. UIKit's own automatic style
  (`UIScrollEdgeEffect.Style.automatic`) only blurred the status bar's strip on this
  scroll view, which is not what the system's apps look like. So `AutomaticEdgeEffect` is
  resolved by the shell from the iOS version (soft on 26, hard from 27 on); a later
  version with yet another look needs a new rule here.
- The soft effect goes by itself when the scroll view is back at an end of its content.
  The hard one did not: once shown it stayed, and it was shown from the start when the
  style was set before the first layout. So the shell hides the effect of an edge
  (`UIScrollEdgeEffect.isHidden`) while nothing is under the bars there.
- The soft effect forms around what an element shows, not around its frame: a bar without
  buttons gives none, and the titles (the shell's own labels) give one that ends a little
  above the bar's lower edge, so on a tab's first page without actions the soft effect is
  slightly shorter than on other pages. The hard surface always ends at the bar's lower
  edge.

### The effect drawn by Qt Quick (iOS 26)

Why the system's effect is not used: on iOS 26.7.2 `UIScrollEdgeEffect` is built
differently. Its main part is a copy of the scroll view's *background* (a capture-only
backdrop layer at the back of the scroll view), laid over the scroll view's *content*
through a mask: with the soft style up to 85 % of it and no blur at all, with the hard
style a blur of the content with 90 % of the background on top, cut off at the bar's
lower edge, without a hairline. Behind the stand-in scroll view the "background" is
Qt's content itself, so the system lays the content over the content and nothing
changes on screen, with either style. The same scroll view with UIKit labels in it
showed both styles as described, so it is not a matter of how the scroll view is set
up. The stand-in still exists on iOS 26 (the tab bar controller wants a content scroll
view), with both edges' effects hidden.

What is drawn instead (`ScrollEdgeBlur.qml`, one item over the shell's tabs, created by
`AppShell` when the backend asks for it):

- The strip of the current tab under the bars (and 16 logical pixels beyond) is captured
  live with a `ShaderEffectSource`, put on the window's color and blurred. The window's
  color is needed for a tab whose content has no background of its own; content behind
  the `AppShell` item other than the window's color is not part of the picture.
- The blur is the shell's own (`scrolledgereduce.frag`, `scrolledgeblur.frag`,
  `scrolledgeband.frag`): the strip is reduced to cells of 4 x 4 logical pixels, each
  the mean of all the pixels around it, the cells are blurred with a Gaussian of 14
  logical pixels in 16 bit float textures, and the result is dithered. It was
  `MultiEffect` (blur 1, blurMax 64) at first, and the Gaussian is fitted to that look.
  `MultiEffect` flickered on the iPhone 16: the blur of a list's dividing line is
  fainter than one step of an 8 bit channel, on a screen with three pixels per logical
  pixel its strength changed from frame to frame as the line moved, and rounded to 8
  bits that was a band over the whole width, one step lighter, that came and went
  while a list moved slowly. The route test checks for it (`drawn effect` checks in
  `tests/auto/routetest.cpp`).
- Soft: a fade, opaque over the outer three quarters of the bars' area and clear
  16 pixels beyond it. Hard (top only): no mask, the blur ends at the bars' lower edge
  with a hairline of one device pixel in the system's separator color for the window's
  lightness. The bottom edge is always soft; with the search tab's keyboard up the strip
  is the 180 pixels above the keyboard's top, not the whole inset.
- An edge fades in over the first 12 pixels that content reaches under its bars.

How close it is to the system's looks (compared by screenshots, not by numbers):

- Against iOS 27 (the system's effect over the same gallery page): the soft band ends at
  about the same height, and the hard surface ends with a hairline at the bar's lower
  edge as there.
  The system also lightens what it blurs; the drawn effect only blurs, so text under the
  bars remains a darker smear than on iOS 27. The hard surface on iOS 27 comes and goes
  with UIKit's own animation, here with the 12 pixel fade.
- Against iOS 26's own effect in a UIKit app: that soft look is a fade into the
  background without blur, and that hard look has no hairline. The drawn effect follows
  the looks named in the table above (blur; hairline) on purpose, so that an app gets
  the same two looks on both systems.
- It is a second rendering pass where the system's costs Qt nothing.

Accessibility settings. The system's bars and its own effect follow Reduce Transparency
and Increase Contrast (Settings, Accessibility, Display & Text Size) by themselves. The
drawn effect is told: the iOS backend reads `UIAccessibility.isReduceTransparencyEnabled`
and `UIAccessibility.isDarkerSystemColorsEnabled`, listens to their change notifications
and passes both on through the backend interface, so a change takes effect while the app
runs.

| Setting | Soft | Hard (top only) |
|---|---|---|
| Reduce Transparency | no blur, nothing is captured: the bars' area is filled with the window's color, opaque, and that color fades out over the 16 pixels beyond the bars | no blur: the bars' area is filled with the window's color, opaque, and ends at the bars' lower edge with the hairline |
| Increase Contrast | as without, plus a line at the lower edge of the top bars | the hairline becomes that line |
| both | the opaque band with the line | the opaque band with the line |

The line of Increase Contrast is one logical pixel high, black (white on a dark window)
at 60 % opacity, where the hairline is one device pixel in the separator color. The
bottom edge gets no line: the system outlines its floating tab bar itself and has no
line across the screen there. With Reduce Transparency an edge still comes in over the
first 12 pixels that content reaches under its bars, and a list at rest has nothing over
it, as without the setting. These looks are the shell's choice, made so that no text
shows under the clock and the title; they were looked at on the desktop (the test host
with its test backend), not yet next to the system's bars on an iPhone with iOS 26.

See [decision 0016](decisions/0016-system-scroll-edge-effect.md).

## Keyboard

`Keyboard` (a singleton) gives the software keyboard as an inset of the window, as Flutter
does with `MediaQuery.viewInsets.bottom`: the page stays where it is, and content that has
to stay above the keyboard pads itself with `Keyboard.inset`
([decision 0026](decisions/0026-keyboard-as-an-inset.md)).

```qml
Component.onCompleted: Keyboard.followsCursor = false
ListView { anchors.fill: parent; bottomMargin: Keyboard.inset }
```

| Property | |
|---|---|
| `inset` | The height of the part of the window the keyboard covers, in logical pixels. On iOS it moves frame by frame with the keyboard's own animation; only a docked keyboard has one |
| `targetInset` | The value `inset` moves to |
| `visible` | Whether a keyboard is shown (also a floating one, which has no inset) |
| `animationDuration` | The duration of the keyboard's last animation in ms, as the system reports it |
| `followsCursor` | `true` (the default): Qt's own way on iOS, the whole window moves up for the text cursor. `false`: the window stays; set it before the first text field gets focus |

`Keyboard.hide()` closes the keyboard and takes the focus from the text field, for a tap beside it
or a Done button. On iOS it is the faster way: the app stands still for half as long as with
`focus = false` ([decision 0036](decisions/0036-keyboard-closes-first.md)). `PageNavigator` closes
the keyboard the same way when it changes the page.

The inset counts for the window that has the keyboard, and only where that is a window of
the app's own on the screen
([decision 0047](decisions/0047-hosted-content-in-a-glass-box.md)):

- A window in a native container, as the item of `NativeExtras.Dialogs`' `GlassBox` has
  one, is kept above the keyboard by the container. While a field in it has the keyboard,
  `inset` is 0 and `visible` is true: the pages of the window behind stay where they are.
- While a view of the system has the keyboard, the inset is 0 as well. The search field of
  a native `AppShell` is such a view; its keyboard is part of `AppShell.bottomInset`.
- When the keyboard stays and the focus goes from one to the other (a page field has the
  keyboard, a box with a field opens over it and closes again), the inset follows in both
  directions, along the keyboard's last duration.

On iOS whose keyboard it is is asked of UIKit's first responder, at every keyboard
notification and at every change of Qt's focus window. Elsewhere it is Qt's focus window. A
window in a native container says that it is one, with the dynamic property
`_nativeextras_hosted`; a child of a foreign window alone is none, since an app's main Qt
window may lie in a native UI.

On iOS the inset is a port of the Flutter engine's keyboard handling: a hidden view is
animated inside the keyboard notification, where UIKit gives it the keyboard's curve, and
the spring of that animation is evaluated at each frame of the frame clock, one display
period ahead (the frame that tick prepares). On other platforms the inset follows
`QInputMethod::keyboardRectangle` without animation.

Qt 6.11 has no switch for its window scroll. `followsCursor: false` takes Qt's keyboard
gesture recognizer off the window, which is what Qt's scroll depends on; Qt's gesture that
hides the keyboard by dragging into it goes with it. Switched off while Qt has the window
moved, it takes effect once the keyboard has hidden. If a later Qt moves the window anyway,
a warning is logged once. The adjustment for Slide Over on iPad is not ported.

## Constraints of the native backend

These come from the experiment the backend was taken from
(https://github.com/TributeOne/qt-native-ios-shell, `docs/findings.md`, measured on an
iPhone 15 Pro Max with iOS 27.0.1 and Qt 6.11.3).

- **The window must extend under the system bars** (`Qt.ExpandedClientAreaHint`)
  and the shell must fill it. The bars lie over the Qt view; the glass shows the
  Qt content below it.
- **Touches**: the tab bar controller covers the whole screen. Its host view returns
  `nil` from `hitTest` unless the touch lands in a bar or a control, so everything else
  reaches the Qt view. Qt raises its view when the window is shown or activated; the bars
  are put back on top one event later.
- **A standalone navigation bar per tab, not a `UINavigationController`.** A navigation
  controller's container transition runs over Qt's Metal layer and is not in step with
  Qt's page, and its bar refuses `pushItem`. A standalone bar in turn does not animate
  `pushItem`/`popItem` at all (the system animates item changes only as part of a
  navigation controller's transition). So Qt drives the bar: on every frame the top
  page's title rides on Qt's top page, the title below on the page below (the parallax)
  and fades as it is covered, and the bar's buttons fade with a 4.4 pt slide when the back
  button belongs to the top page only. This is also the only way for the bar to follow the
  finger of a back swipe. Measured: the titles are within one display frame of Qt's page.
- The titles are labels over the bar, not UIKit's: a long title is cut 72 pt from each
  edge instead of being laid out around the buttons. The actions of a page appear with
  the push and go at the end of the pop; they fade only together with the back button.
- **A pop is decided by Qt.** The back button does not change the bar; it asks the shell,
  which pops the navigator (after a running back swipe has ended), and the bar keeps the
  popped page until Qt's transition is over, so a swipe that is given up needs no undo.
- **Search**: UIKit takes a search controller only from a view controller inside a
  `UINavigationController`, so the search tab's view controller sits in one whose own bar
  is hidden. The results are Qt's, so the keyboard is not dismissed by scrolling. A push
  in the search tab and a tab switch end editing.
- **120 Hz** is not the shell's business and is off unless the app asks for it: a call of
  `NativeExtras::setHighRefreshRateEnabled(true)` before the `QGuiApplication` is
  constructed, and on iPhone `CADisableMinimumFrameDurationOnPhone` in the app's
  `Info.plist`. See [core.md](core.md). Once enabled, the request also reaches the display
  links UIKit creates for the native bars, from a queue of its own, which is why the table
  of links in `src/core/refreshrate_ios.mm` is locked.
- **VoiceOver**: Qt's view and the bars' host are two full-screen siblings, which
  VoiceOver would read one after the other. The backend sets an explicit order on their
  parent: navigation bar (buttons, title), Qt content, accessory bar, tab bar. The driven
  titles are headers; a finished page change moves the cursor to the new title; the escape
  gesture goes back. On Qt's side (`shellaccessibility_ios.mm`) the rows of a list are
  sorted top to bottom and a focused row behind a bar is scrolled into view; a three-finger
  swipe scrolls the list by a page of what shows between the bars, which is Core's
  `setAccessibleScrollEnabled()` turned on for as long as the native bars are shown
  ([core.md](core.md#voiceovers-scroll-gesture)). Since
  [decision 0049](decisions/0049-voiceover-scroll-reaches-the-flickable.md) a swipe up
  goes further down the list and a swipe down back; before, it was the other way round.
  The rows a list brings into view are known to VoiceOver only with Core's
  `setAccessibleRowsEnabled()`, which an app turns on itself
  ([core.md](core.md#an-item-views-rows-for-assistive-technology)). These fixes replace
  methods of private classes of Qt's iOS plugin by name; if a Qt version renames them,
  they are left out with a warning. Window titles should be empty on iOS: Qt's VoiceOver
  bridge reads a title as an element over the whole screen.
- A `ListView` that keeps a current item keeps its delegate alive however far it has
  scrolled away, and VoiceOver reads it; lists under the shell use `currentIndex: -1`.

Not taken over from the experiment: the expanding player card (a second Qt window in a
native card), the navigation-controller variant of the navigation bar, UIKit's own item
animation, and the diagnostic switches and probes (screen probe, bar trace, VoiceOver
audit and log).
