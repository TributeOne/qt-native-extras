# The app shell (`NativeExtras.Shell`)

The shell is what surrounds an app's pages: a tab bar, a navigation bar per tab, a search
tab and an accessory bar above the tab bar. An app describes it once in QML; one of two
backends shows it:

- **Native**: the system's own bars over the Qt content. Today: iOS 26 or later.
- **Qt Quick**: plain Qt Quick Controls. Everywhere, and selectable on iOS.

Status: new. The automated tests and the Qt Quick backend (macOS, iOS 17 simulator) were
run. The native backend builds for iOS and is a generalized port of code that ran in the
experiment, but in this form it has not been run on a device yet; its hand test is
`tests/manual/shell.md`.

## Interface

```qml
import QtQuick
import NativeExtras.Navigation
import NativeExtras.Shell

Window {
    visible: true
    // the content extends under the status bar and the home indicator
    flags: Qt.platform.os === "ios" ? Qt.Window | Qt.ExpandedClientAreaHint : Qt.Window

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
bar's back button pops the navigator.

### Types

| Type | Properties, signals |
|---|---|
| `AppShell` (Item) | `backend`: `AppShell.Automatic` (default), `Native`, `QtQuick`. `activeBackend` (read-only): `Native` or `QtQuick`. `nativeAvailable` (read-only). `tabs` (read-only list of the `ShellTab` children, in their order). `currentIndex`. `accessory`: a `ShellAccessory` or null. `topInset`, `bottomInset` (read-only): what the bars cover of the current tab. Attached to any item inside a tab: `AppShell.topInset`, `AppShell.bottomInset` |
| `ShellTab` (Item) | `title`. `icon.name`, `icon.source`. `role`: `ShellTab.Standard` (default) or `ShellTab.Search`. `searchText` (read-only): the search field's text, live, `""` when the search ends. `navigator`: the tab's `PageNavigator`; the first one among the children unless set. `topInset`, `bottomInset` (read-only). The children are the tab's content |
| `NavigationBar` (attached to a page's root item) | `NavigationBar.title`. `NavigationBar.trailingActions`: list of `ShellAction`, the first one outermost |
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
| Insets | from UIKit's safe area, the accessory, the search field and the keyboard | the bars' heights; they pad for the window's safe area (Qt 6.9 or later) |

`backend: AppShell.Native` on a system without native bars uses the Qt Quick backend;
`activeBackend` says which one runs. Switching the backend at run time is supported: the
old bars go, a running search ends (`searchText` becomes `""`), the insets are reported
anew.

The backends implement one private C++ interface (`shellbackend_p.h`): the shell tells a
backend the tabs, each tab's bar entries, the transition values and the accessory; the
backend reports tab selections, back taps, the search text and the insets. A third
implementation, without bars, is the test backend of `tests/auto`.

## Constraints of the native backend

These come from the experiment the backend was taken from
(https://github.com/TributeOne/qt-native-ios-shell, `docs/findings.md`, measured on an
iPhone 15 Pro Max with iOS 27.0.1 and Qt 6.11.3).

- **The window must extend under the system bars** (`Qt.ExpandedClientAreaHint`, Qt 6.9
  or later) and the shell must fill it. The bars lie over the Qt view; the glass shows the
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
  is hidden. The results are Qt's, so they do not scroll under UIKit's scroll edge effect
  and the keyboard is not dismissed by scrolling. A push in the search tab and a tab
  switch end editing.
- **120 Hz** needs two things: `CADisableMinimumFrameDurationOnPhone` in the app's
  `Info.plist` (see `examples/gallery/ios/Info.plist.in`), and a frame rate range on Qt's
  display link, which Qt 6.11 does not set. `NativeExtras.Core` asks for 80 to 120 Hz on
  every `CADisplayLink` as it is added to a run loop (`src/core/framelog_ios.mm`, a method
  swap installed before `main`); it applies to every app that links a module of this repo,
  with or without the shell. The table of links it keeps is locked, because UIKit adds
  links from a queue of its own.
- **VoiceOver**: Qt's view and the bars' host are two full-screen siblings, which
  VoiceOver would read one after the other. The backend sets an explicit order on their
  parent: navigation bar (buttons, title), Qt content, accessory bar, tab bar. The driven
  titles are headers; a finished page change moves the cursor to the new title; the escape
  gesture goes back. On Qt's side (`shellaccessibility_ios.mm`) the rows of a list are
  sorted top to bottom, a three-finger swipe scrolls the list by a page and a focused row
  behind a bar is scrolled into view. These last fixes replace methods of private classes
  of Qt's iOS plugin by name; if a Qt version renames them, they are left out with a
  warning. Window titles should be empty on iOS: Qt's VoiceOver bridge reads a title as an
  element over the whole screen.
- A `ListView` that keeps a current item keeps its delegate alive however far it has
  scrolled away, and VoiceOver reads it; lists under the shell use `currentIndex: -1`.

Not taken over from the experiment: the expanding player card (a second Qt window in a
native card), the navigation-controller variant of the navigation bar, UIKit's own item
animation, and the diagnostic switches and probes (screen probe, bar trace, VoiceOver
audit and log).
