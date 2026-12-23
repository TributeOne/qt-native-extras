# qt-native-extras

Add-on modules for Qt Quick that make an app feel at home on a phone, starting with iOS:

- **Real system bars over Qt content.** On iOS 26 the tab bar, navigation bar and search
  field are UIKit's own, made of Liquid Glass, while Qt Quick renders everything beneath
  them. Content that scrolls under the bars gets a scroll edge effect: the system's own
  on iOS 27, one drawn by Qt Quick on iOS 26, where the system's does not work over Qt
  content. That effect on iOS 26 is the only thing that is imitated.
- **Scroll physics and page transitions that feel native.** The iOS bounce, fling and
  back swipe, and Android's scrolling with its hard edges and stretch, ported from Flutter
  and checked against it numerically.
- **A media session.** What the app's own player plays shows up on the lock screen and in
  Control Center, and their buttons come back to the app.

Each module is a static library with a QML module (C++/QML, BSD 3-Clause). An app links
only the ones it wants and describes its shell once in QML:

```qml
AppShell {
    ShellTab {
        title: qsTr("Home")
        icon.name: "house"
        PageNavigator { initialPage: homePage }
    }
    ShellTab {
        title: qsTr("Search")
        role: ShellTab.Search
        onSearchTextChanged: results.filter(searchText)
    }
}
```

On iOS 26 this gives the native bars; everywhere else, and on request, plain Qt Quick
Controls with the same interface.

<p>
  <img src="docs/media/gallery-start.png" width="190" alt="The gallery's start page under the native tab bar and navigation bar">
  <img src="docs/media/scroll-edge-effect.png" width="190" alt="A list scrolling under the navigation bar at 120 fps">
  <img src="docs/media/navigation-bar.png" width="190" alt="Navigation bar with back button, title and actions">
  <img src="docs/media/search.png" width="190" alt="The native search field over a filtered Qt list">
</p>

The gallery on an iPhone with iOS 27: every bar, button and the search field is UIKit's;
the lists and controls beneath are Qt Quick.

<p>
  <img src="docs/media/android-start.png" width="190" alt="The gallery's start page on Android, drawn under the status bar and the gesture bar">
  <img src="docs/media/android-start-dark.png" width="190" alt="The same page in the dark color scheme">
  <img src="docs/media/android-back-preview.png" width="190" alt="The system's back gesture on Android: the top page shrinks and shows the page below">
</p>

The gallery in an Android 16 emulator. These bars are Qt Quick Controls in the Material
style (the Qt Quick backend), not Android's own components; those are a later step of the
[roadmap](docs/roadmap.md). What is there on Android: content edge to edge under the
status bar and the gesture bar, and the system's back gesture with its preview. The
pages move with Android's own transition there, and the preview is its predictive back
transition, both ported from Flutter.

## Status

Early. The APIs are not stable and nothing is packaged.

| Part | State |
|---|---|
| Scroll physics, page transitions | Compared with a reference of the Flutter classes in automated tests; used on an iPhone at 120 Hz |
| Scroll physics, Android behavior | Flutter's Android scrolling (`physics: Clamping`, the default on Android), compared with the reference in the same tests on macOS and in an Android emulator. Not yet tried under a finger on a real device. The stretch at the edges is drawn as a plain scale, which is Flutter's fallback and not what its shader shows on a device ([docs/android.md](docs/android.md#scrolling)) |
| App shell, native backend | iOS 26 or later; passed its hand test (`tests/manual/shell.md`) on iPhones with iOS 26.7 and iOS 27.2. The scroll edge effect is the system's on iOS 27 and drawn by Qt Quick on iOS 26 |
| App shell, Qt Quick backend | Runs on macOS, iOS and Android |
| Keyboard inset | iOS: Flutter's keyboard animation, compared with a reference of it in automated tests, and the switch that stops Qt's window scroll; passed its scenario (`tests/scenarios/KeyboardScenario.qml`) on an iPhone and in the iOS 17.5 simulator; the hand test (`tests/manual/keyboard.md`) is not complete. Elsewhere it follows Qt's keyboard rectangle without animation |
| Android | Edge to edge with the shell's insets, Android's page transition, the system's back gesture with its preview, the media session, the comparison tests on a device. Run in an emulator with Android 16 only, not yet on a real device. See [docs/android.md](docs/android.md) |
| Media session | iOS backend, passed its hand test (`tests/manual/media.md`) on iPhones with iOS 26.7 and iOS 27.2. Android backend, run in an emulator only. macOS backend, run on macOS 15 under the control of a script; its hand test has not been done yet. Automated test of the platform-independent part. No Linux or Windows backend yet |
| Alerts, menus | `Alert`: the system's alert on iOS and macOS, Qt Quick Controls elsewhere or on request. `PopupMenu`: the system's menu on macOS through Qt and on iOS 17.4 or later as a UIMenu of its own, Qt Quick Controls elsewhere or on request. Automated tests of the interface and of the Qt Quick backends, and of what the iOS menu is given and does with a choice; the iOS menu was opened and an entry chosen on an iPhone; the hand tests of the system's alerts and menus have not been done yet (`tests/manual/dialogs.md`, `tests/manual/menus.md`) |
| Glass box | `GlassBox`: an item of the app, a form say, in a box of the system's glass in the middle of the screen, on iOS 26 or later; a pane of Qt Quick Controls on request. Automated tests of the interface, of the Qt Quick backend and of the hosting of the item. The native box was run on an iPhone 15 Pro Max with iOS 27.2 with touches and text injected inside Qt (geometry over repeated openings, the keyboard, the rectangles told to assistive technology); not yet under a finger, with VoiceOver, rotated or on an iPad, and its hand test has not been done (`tests/manual/dialogs.md`) |
| Sheet | `Sheet`: an item of the app, a list or a form say, in the system's sheet from the lower edge, on iOS 26 or later, with the system's material, grabber and gestures; a pane of Qt Quick Controls on request. A drag over a list that scrolls is the list's, elsewhere the sheet's. Automated tests of the interface, of the Qt Quick backend and of the hosting of the item. The native sheet was run on an iPhone 15 Pro Max with iOS 27.2 with touches injected inside Qt and with touches sent through UIKit from inside a test build (geometry over repeated openings, the drag rule, every way out, the keyboard, the rectangles told to assistive technology); not yet under a real finger, with VoiceOver, rotated or on an iPad, and its hand test has not been done (`tests/manual/dialogs.md`) |
| Edit menu and loupe over Qt's text | `TextEditMenu`: the system's edit menu on iOS. `TextLoupe`: the system's loupe on iOS 17 or later; whether it shows Qt's content cleanly is still to be seen on a device. Automated tests of the interfaces against recording backends; not yet run on a device (`tests/manual/text.md`) |
| System text size | `TextScale`: iOS reads the system's text size (Dynamic Type) and follows it while the app runs, with the Flutter engine's factors; 1.0 elsewhere. Automated test of the table against Flutter's numbers and of the change signals on the desktop; not yet run on a device (`tests/manual/text.md`) |
| Audio session led by the app, system volume, background time | iOS only. Build and link; not run on a device from this repo yet. Setting the volume has no documented interface on iOS ([docs/media.md](docs/media.md#setting-the-systems-volume-systemvolume)) |
| Android backend for the bars; Linux, Windows | Not started. The interfaces are designed to take them ([decision 0004](docs/decisions/0004-one-interface-per-feature.md)) |

The modules grow with what real apps need ([decision 0005](docs/decisions/0005-scope-driven-by-real-apps.md)).
Why things are the way they are is recorded in [docs/decisions](docs/decisions/README.md).
The approach was first proven in an experiment,
[qt-native-ios-shell](https://github.com/TributeOne/qt-native-ios-shell), which also holds
the measurements.

This project is not affiliated with or endorsed by The Qt Company or Google. Qt is a
trademark of The Qt Company; Flutter is a trademark of Google LLC.

## Modules

| QML module | Link target | What it has |
|---|---|---|
| `NativeExtras.Core` | `NativeExtras::Core` | `FrameClock` (C++: one tick per rendered frame with a sub-millisecond time, shared by all animations here), `FrameLog` (QML singleton: frame rate and frame phases per run of frames), `setHighRefreshRateEnabled()` (C++: 120 Hz on ProMotion devices, off unless the app asks), `setInteractiveRenderThreadEnabled()` (C++: Qt Quick's render thread in the main thread's scheduling class on iOS and macOS, off unless the app asks), `setAccessibleScrollEnabled()` (C++: VoiceOver's swipe with three fingers scrolls the `Flickable` around the element, on iOS, off unless the app asks; the rule has an automated test, the gesture was sent to elements from inside a test build on an iPhone 15 Pro Max with iOS 27.2, VoiceOver itself has not been run) and `setAccessibleRowsEnabled()` (C++: the rows of a `ListView` or `GridView` stay known to assistive technology after the view was scrolled, which Qt 6.11 does not see to, on every platform, off unless the app asks; automated test, and run the same way on that iPhone). See [docs/core.md](docs/core.md) |
| `NativeExtras.Physics` | `NativeExtras::Physics` | `PlatformScroller`: scrolls a `Flickable`/`ListView` with iOS bounce, fling and gesture rules, a port of Flutter's `BouncingScrollPhysics`, or with Android's fling, hard edges and stretch overscroll, a port of Flutter's `ClampingScrollPhysics` and `StretchingOverscrollIndicator`. Its `physics` property chooses: `Platform` (the default: Android's on Android, the iOS one everywhere else), `Bouncing` or `Clamping`. `PageScroller`: turns pages that lie side by side, a port of Flutter's `TabBarView` |
| `NativeExtras.Navigation` | `NativeExtras::Navigation` | `PageNavigator`: a page stack with the iOS push/pop transition and an interactive back swipe, a port of Flutter's `CupertinoPageRoute`; on Android by default with Android's transition and its predictive back transition, a port of Flutter's `MaterialPageRoute` there (`pageTransition` selects either) |
| `NativeExtras.Shell` | `NativeExtras::Shell` | `AppShell` with `ShellTab`, `ShellAccessory`, `ShellAction` and the `NavigationBar` attached properties: tab bar, navigation bar per tab, search tab and accessory bar, described once in QML. Native bars with the system's scroll edge effect on iOS 26 or later, Qt Quick Controls everywhere. `Keyboard`: the software keyboard as an inset of the window. See [docs/shell.md](docs/shell.md) |
| `NativeExtras.Media` | `NativeExtras::Media` | `MediaSession`: what the app's own player plays, shown in the system's media controls (lock screen, Control Center, headphone buttons), with the system's commands, interruptions and the audio session coming back as signals. It never plays audio. Backends: iOS, Android and macOS; elsewhere it does nothing. `AudioSession` (C++, iOS): the audio session led by the app, with the system's answer to an activation, and the output volume. `SystemVolume` (C++, iOS): sets the system's volume, without a documented interface of iOS. See [docs/media.md](docs/media.md) |

| `NativeExtras.Background` | `NativeExtras::Background` | `BackgroundTask`: time to finish something after the app left the foreground. Backend: iOS; elsewhere a task is granted and never expires. See [docs/background.md](docs/background.md) |
| `NativeExtras.Dialogs` | `NativeExtras::Dialogs` | `Alert` with `AlertButton`: a question or a notice with a few buttons, also as an action sheet. Backends: the system's alert on iOS and macOS, Qt Quick Controls in the app's style everywhere; switchable while the app runs. `GlassBox`: shows an item of the app in a box in the middle of the screen, of the system's glass on iOS 26 or later, moved with the keyboard by the system; a pane of Qt Quick Controls on request. `Sheet`: shows an item of the app in a sheet from the lower edge, the system's on iOS 26 or later; a pane of Qt Quick Controls on request. See [docs/dialogs.md](docs/dialogs.md) |
| `NativeExtras.Menus` | `NativeExtras::Menus` | `PopupMenu`: opens a `Menu` of Qt Quick Controls as the system's menu (macOS; iOS 17.4 or later) or as itself; switchable while the app runs. See [docs/menus.md](docs/menus.md) |
| `NativeExtras.Text` | `NativeExtras::Text` | `TextEditMenu`: the system's edit menu (Cut, Copy, Paste, Select All, Look Up, Share, the app's own) over a text selection that the app draws itself in Qt Quick. `TextLoupe`: the system's loupe over that text while a handle is dragged. iOS only, elsewhere `supported` is false and the app shows its own. `TextScale`: the text size chosen in the system's settings as a factor (Dynamic Type on iOS, 1.0 elsewhere). See [docs/text.md](docs/text.md) |

Dependencies: Core ← Physics ← Navigation ← Shell, and Core ← Dialogs. Media, Background, Menus and Text stand alone. Linking a module
brings the ones it depends on. The Qt Quick backends of Shell and Dialogs use Qt Quick Controls; Menus
opens a Menu of Qt Quick Controls.

The scroll and transition code follows Flutter 3.41.7 (see `docs/flutter-reference.md` and
`THIRD_PARTY_NOTICES.md`). The tests compare it with a Python port of the Flutter
classes: positions agree to 1e-6 logical pixels.

## Use in an app

```cmake
add_subdirectory(qt-native-extras)
target_link_libraries(myapp PRIVATE NativeExtras::Navigation)
```

```qml
import QtQuick
import NativeExtras.Navigation
import NativeExtras.Physics

Window {
    id: window

    width: 400
    height: 800
    visible: true

    Component {
        id: listPage

        ListView {
            id: list

            // PageNavigator looks for a property with this name: the scroller takes every
            // touch over the page, so the back swipe competes with scrolling in it
            readonly property PlatformScroller scroller: PlatformScroller {
                target: list
                tapEnabled: true
                onTapped: (x, y) => {
                    if (list.itemAt(x, y))
                        navigator.push(listPage);
                }
            }

            model: 100
            delegate: Text {
                required property int index

                height: 44
                text: "Row " + index
            }
        }
    }

    PageNavigator {
        id: navigator

        anchors.fill: parent
        pageColor: "white"
        initialPage: listPage
    }
}
```

Things to know:

- Set `QML_NO_TOUCH_COMPRESSION=1` before creating the application (see
  `tests/auto/main.cpp`). Qt Quick otherwise merges touch moves per frame, and the scroll
  physics need every event.
- `PlatformScroller` takes every touch over its target: rows get `tapped(x, y)`; controls
  inside the list get no touches. One finger at a time. With `pressThrough: true` the
  rows' own controls get the presses instead and show their pressed state; a finger's
  press reaches them after Flutter's 100 ms press timeout (at once when the finger lifts
  first), a mouse press at once, and a row loses its press (`canceled()`) when the scroll
  drag wins. `tapped` is not emitted then. How long a finger's press is held back is the
  scroller's `pressTimeout` (ms), by default Flutter's `kPressTimeout` of 100; an app that
  wants rows to show pressed later while a list is scrolled sets it longer. It is read at
  touch down, so a change applies from the next touch. While the list drags or flings, its vertical
  `ScrollIndicator` and `ScrollBar` are active; a `ScrollBar` that is hovered or pressed
  works out its `active` again itself (Qt 6.11) and may hide while the list still
  scrolls. See `platformscroller.h` and
  `docs/flutter-reference.md` (section 7.1).
- A drag handle in a row of such a list needs the press before the finger moves: mark it
  with `PlatformScroller.pressAtOnce: true`, and a finger's press on it is not held for
  the 100 ms. A `MouseArea` with `preventStealing: true` then keeps the touch, so the list
  never scrolls from the handle; an item that does not keep its grab still loses the touch
  to a vertical drag. The mark may sit on any item over the handle, also a plain `Item`
  that takes no input: the scroller only looks at where the press lies. A control with
  its own horizontal gesture in a row (a `Slider`, an item swiped sideways) needs the mark
  too; without it the list takes a fast horizontal swipe.
- A row that is swiped sideways (to reveal actions) also gets
  `PlatformScroller.sidewaysDrag: true`, beside `pressAtOnce`. It then competes for the finger
  as a horizontal recognizer does in Flutter, also when the finger drifts a little vertically
  on a slow swipe; a vertical travel that passes 18 lp first, or on the same move, still
  scrolls the list. The row's part: it takes the press (it is the touch's exclusive grabber)
  and, once its own sideways travel passes its threshold, sets `keepTouchGrab`. The list
  waits for that from the move on which the sideways travel passes 18 lp, also over later
  moves (a row that decides a frame late, or sees every other move under Qt Quick's touch
  compression), until the vertical travel passes 18 lp: then the list takes the touch and
  the row is canceled. A row that never keeps its grab (nothing to reveal on that side) is
  canceled at the release, without a click, also after a short diagonal nudge. A press that
  the row holds back and sends to the window again (same point and timestamp) goes to the
  content as it is; touches that a host forwards (`QQuickWidget`) are followed as any. With
  the mark alone (no `pressAtOnce`) the held press reaches the row at the slop only where the
  row is alone with the list's drag, not inside a `PageScroller`, in the edge strip or beside
  a drag handler. See `docs/decisions/0043-sideways-drag-rows-compete.md`.
- Qt Quick's touch compression (on unless the app sets `QML_NO_TOUCH_COMPRESSION`) merges the
  moves of a frame before the items see them. Marked rows (`sidewaysDrag`) wait for that;
  every other control in a list (a `pressAtOnce` row, a `Slider`, a reorder handle) keeps
  the scroller's one-move wait and can lose a sideways swipe to the list with compression
  on, so set `QML_NO_TOUCH_COMPRESSION=1` before the application is made. Even a marked row
  is canceled when a whole flick, moves and lift, falls into one frame.
- The mouse drags neither a list nor pages, as in Flutter: it clicks, selects text and moves the
  `ScrollBar`. The wheel, a trackpad, a finger and a stylus scroll.
- `PlatformScroller.physics` is `PlatformScroller.Platform` unless set: Android's behavior
  on Android, the iOS one everywhere else, desktop included. Set `Bouncing` or `Clamping`
  to have one of them on every platform. With `Clamping`, a list that does not fill the
  window should have `clip: true`: the stretch draws its content up to 3.2 % of the list's
  height beyond the far edge.
- For a pull to refresh, `PlatformScroller` has `dragging` and `dragDistance`: how far the
  list was pulled down since the drag began, counted like Flutter's `RefreshIndicator` does.
  With `Clamping`, set `stretchAtStart: false` until the indicator is armed, so that the list
  does not stretch under it.
- Pages side by side (tabs) go into a `PageScroller`, which lies around their horizontal
  `ListView`. A finger that goes sideways turns the page, one that goes up or down scrolls the
  `PlatformScroller` in it. `page` tells where the pages are, also between two, and `goTo()`
  moves there. Once the finger has lifted (or `goTo()` runs), the page the pages go to takes a
  tap at once, while they still move. See `pagescroller.h` and
  `examples/gallery/SidePagesPage.qml`.
- A two-finger scroll on a Mac trackpad drags the list like a finger: past an edge with
  friction, and on lift it flings or springs back with the physics Flutter uses on macOS
  (quicker to stop than a touch's fling); the system's own momentum is not used. Fingers
  resting on the trackpad stop a fling. A mouse wheel, and a trackpad on the other
  platforms, scroll within the edges without a fling, as before. See `platformscroller.h`
  and `docs/flutter-reference.md` (section 18).
- Every page of a `PageNavigator` except the first can be swiped back from the left edge
  (`edgeWidth`), whatever it contains. A control inside the strip still gets taps; a
  horizontal drag that starts there becomes the back swipe once it passes the touch slop.
- A page can refuse to be left, say while it saves: `PageNavigator.canPop: false` on its root
  item stops the back swipe, the system's back and the native bar's back button, and
  `PageNavigator.onPopRefused` reports each refused one, so that the page can ask. `pop()` from
  code is not asked, so a back button of the app's own looks at `canPop` itself.
- A page knows whether it is the one on top: `PageNavigator.isCurrent` on its root item, from the
  start of its push. `PageNavigator.arrived` turns true once its first transition has finished.
- Give a `PageNavigator` `focus: true`, also one inside a page. The page that comes in then has
  the keys from the start, in the item that asks for them (`focus: true`), and the page below
  gets them back when a pop begins, in the item that had them. A back swipe closes the keyboard
  as it begins, and it stays closed, however the swipe ends. A field beside the navigator keeps
  the focus. Once the user is in a field of a page, its keyboard closes when another page
  covers it, also without `focus: true`: the field no longer takes what is typed there. A
  covered page that asks for the focus gets it when it is back.
- A covered page keeps its layout, as under Flutter's `Offstage`: it stays `visible`, so a
  `Page`'s header and footer stay in place and a list at its end is still there after the pop.
  It is not drawn, takes no pointer, is not in the tab chain and is not read out. What should
  pause while the page is covered can follow `PageNavigator.isCurrent`.
- `PageNavigator.pageTransition` chooses how the pages move: `PlatformTransition` (the
  default) is `FadeTransition` on Android and `SlideTransition` everywhere else.
  `SlideTransition` is the iOS transition with the back swipe above; `FadeTransition` is
  Android's, without a back swipe of its own, where the system's back gesture shrinks the
  page as its preview.
- `PageNavigator.barrierColor` dims the page below during a `SlideTransition`, as Flutter's
  `CupertinoPageRoute` does (`#18000000`, the default). `"transparent"` turns it off, as in
  Flutter's `MaterialPageRoute` on iOS.
- With `AppShell`, the pages fill the whole window and the bars lie over them: give lists
  `topMargin: AppShell.topInset` and `bottomMargin: AppShell.bottomInset`, and on iOS
  and Android set the window's `flags` to `Qt.Window | Qt.ExpandedClientAreaHint`.
  See `examples/gallery/Main.qml`.
- Android: the system's back pops the `PageNavigator`. For the gesture's preview the app
  enables the system's back callbacks in its `AndroidManifest.xml` and calls
  `nativeextras_add_android_classes(<target>)` in CMake. See
  [docs/android.md](docs/android.md).
- Android: `MediaSession` needs the same CMake call, and to play in the background a
  service and two permissions in the app's manifest. See
  [docs/media.md](docs/media.md#android).
- 120 Hz on ProMotion devices is opt-in: call `NativeExtras::setHighRefreshRateEnabled(true)`
  (`refreshrate.h`, `NativeExtras::Core`) in `main()` before the `QGuiApplication` is
  constructed, and on iPhone add `CADisableMinimumFrameDurationOnPhone` to the app's
  `Info.plist`. See [docs/core.md](docs/core.md).
- Qt Quick's render thread in the main thread's scheduling class on iOS and macOS is opt-in,
  too: call `NativeExtras::setInteractiveRenderThreadEnabled(true)` (`renderthread.h`,
  `NativeExtras::Core`) in `main()`. See [docs/core.md](docs/core.md#interactive-render-thread).
- VoiceOver's scroll gesture for the lists of a Qt Quick app on iOS is opt-in as well: call
  `NativeExtras::setAccessibleScrollEnabled(true)` (`accessiblescroll.h`,
  `NativeExtras::Core`) after the `QGuiApplication` is constructed. See
  [docs/core.md](docs/core.md#voiceovers-scroll-gesture).
- So is the repair of a `ListView`'s and a `GridView`'s rows for assistive technology,
  which Qt loses when the view is scrolled, on every platform: call
  `NativeExtras::setAccessibleRowsEnabled(true)` (`accessiblerows.h`, `NativeExtras::Core`)
  after the `QGuiApplication` is constructed. See
  [docs/core.md](docs/core.md#an-item-views-rows-for-assistive-technology).
- iOS: use CMake's Xcode generator. The iOS backends are Objective-C++ and Swift; a
  project that adds this one with `add_subdirectory()` should call
  `enable_language(OBJCXX Swift)` in its top-level `CMakeLists.txt`.
- `MediaSession` does not play: the app brings its player. On iOS the app needs the
  `audio` background mode in its `Info.plist` to keep playing in the background (see
  `examples/gallery/ios/Info.plist.in` and `docs/media.md`).

## Build and test

Requirements: Qt 6.11 or later with the Qt Shader Tools module (developed with 6.11.3),
CMake 3.21 or later, Ninja,
Python 3; for iOS, Xcode; for Android, the Android SDK and NDK and a JDK. The paths below
assume Qt in `~/Qt/6.11.3`.

### macOS

```sh
~/Qt/6.11.3/macos/bin/qt-cmake -S . -B build-macos -G Ninja -DCMAKE_BUILD_TYPE=Release
cmake --build build-macos

python3 tools/compare_physics.py    # scroll physics vs. the Flutter reference
python3 tools/compare_route.py      # page transitions and back swipe vs. the reference
ctest --test-dir build-macos        # media session, audio session, background task, scroller presses, trackpad, edges, alerts, the glass box, the sheet, the guards on Qt's iOS accessibility code, VoiceOver's scroll rule, an item view's rows for assistive technology, menus
python3 tools/flutter_ref.py selftest
```

Both compare scripts start the test host
(`build-macos/tests/auto/NativeExtrasTestHost.app`, or `--app <binary>`) with a test
switch and exit with 0 when every scenario is within its limit. The scroll scenarios named
`clamping-*` run with `physics: Clamping`, all others with `Bouncing`, whatever the
platform, so both behaviors are compared on macOS and on a device; those named
`trackpad-*` drive the trackpad's drag and the fast deceleration rate of macOS. The media session's test
is a Qt Test program of its own (`NativeExtrasMediaTest`), and so is the test of the
scroller's `pressThrough` mode (`NativeExtrasPressThroughTest`, real touch and mouse events
on the offscreen platform), of its trackpad scrolling (`NativeExtrasTrackpadTest`, wheel
events with phases on the offscreen platform) and of its edges under a ListView that moves
its content itself (`NativeExtrasTopEdgeTest`, offscreen). The test code lives in
`tests/auto` and is not part of the libraries.

The gallery's scenarios open every page, scroll and swipe back, and leave a step log and a
picture per step:

```sh
tools/run-scenarios.sh              # offscreen; --visible shows the window
```

They run on [qt-quick-uitest](https://github.com/TributeOne/qt-quick-uitest), fetched at
the commit `tests/scenarios/QuickUiTestPin.cmake` names: by the script into
`build-quickuitest/`, or by CMake when it configures (`-DNATIVEEXTRAS_BUILD_SCENARIOS=OFF`
leaves it out). The run folder is `build-macos/scenario-runs/<run id>/`. The scenarios are
in `tests/scenarios`.

`tools/run-scenarios-ios.sh` runs the same scenarios on an iPhone on a cable. It needs the
settings of your machine and account in `tools/scenarios.local.env` (template:
`tools/scenarios.env.example`; git ignores the copy). Run on an iPhone 15 Pro Max with
iOS 27.2.1. The native bars are not Qt Quick items: the scenarios do not reach them there, and
the pictures show the Qt content only.

The gallery shows every module on a page of its own, inside an `AppShell`:

```sh
open build-macos/examples/gallery/NativeExtrasGallery.app
```

On macOS it uses the Qt Quick backend of the shell. Its Media page plays test tones and
shows them in the system's Now Playing (`tests/manual/media.md` lists what to check).

### Linux

```sh
~/Qt/6.11.3/gcc_64/bin/qt-cmake -S . -B build-linux -G Ninja -DCMAKE_BUILD_TYPE=Release
cmake --build build-linux
QT_QPA_PLATFORM=offscreen ctest --test-dir build-linux
```

Qt needs the headers of OpenGL and xkbcommon there (Debian: `libgl-dev`, `libxkbcommon-dev`).
The modules build and their tests pass there with Qt 6.11.0 and 6.11.3 (Debian 13 on arm64,
without a display). The gallery was built, but not looked at. Shell and Background have no
native part on Linux, and `MediaSession` does nothing there.

### iOS (device build)

```sh
~/Qt/6.11.3/ios/bin/qt-cmake -S . -B build-ios -G Xcode \
  -DCMAKE_OSX_SYSROOT=iphoneos -DCMAKE_OSX_ARCHITECTURES=arm64 \
  -DQT_HOST_PATH=$HOME/Qt/6.11.3/macos
xcodebuild -project build-ios/NativeExtras.xcodeproj -scheme NativeExtrasGallery \
  -configuration Release -sdk iphoneos -destination generic/platform=iOS \
  CODE_SIGNING_ALLOWED=NO build
```

The scheme `NativeExtrasTestHost` builds the test host the same way.

To run the gallery on a device, configure with your own
`-DNATIVEEXTRAS_DEVELOPMENT_TEAM=<team id>` and
`-DNATIVEEXTRAS_GALLERY_BUNDLE_ID=<com.yourdomain.gallery>` (for the test host:
`-DNATIVEEXTRAS_TEST_BUNDLE_ID=<com.yourdomain.testhost>`), build without
`CODE_SIGNING_ALLOWED=NO` and with `-allowProvisioningUpdates`, then:

```sh
xcrun devicectl device install app --device <device id> \
  build-ios/examples/gallery/Release-iphoneos/NativeExtrasGallery.app
xcrun devicectl device process launch --device <device id> <com.yourdomain.gallery>
```

On iOS 26 or later the gallery starts with the native bars; its page "Tabs and navigation
bar" switches between the native and the Qt Quick backend while it runs. What to check by
hand is listed in `tests/manual/shell.md` and, for the Media and Keyboard pages,
`tests/manual/media.md` and `tests/manual/keyboard.md`.

The iOS Simulator is of limited use: Qt 6.11's iOS kit has only an x86_64 simulator
slice, and the iOS 26 simulator runtimes are arm64 only, so the native bars cannot be
seen there. An iOS 17 simulator (x86_64 under Rosetta, configure with
`-DCMAKE_OSX_SYSROOT=iphonesimulator -DCMAKE_OSX_ARCHITECTURES=x86_64`) runs the gallery
with the Qt Quick backend.

### Android (emulator or device)

Needs Qt's Android kit, the Android SDK with a platform, build tools and the NDK Qt asks
for, and a JDK (developed with platform 36, build tools 36.0.0, NDK 27.2 and JDK 21).
`ANDROID_SDK_ROOT` and `JAVA_HOME` point to the SDK and the JDK; `adb` is
`$ANDROID_SDK_ROOT/platform-tools/adb` if it is not on your `PATH`.

```sh
~/Qt/6.11.3/android_arm64_v8a/bin/qt-cmake -S . -B build-android -G Ninja \
  -DCMAKE_BUILD_TYPE=Release -DANDROID_SDK_ROOT=$ANDROID_SDK_ROOT \
  -DANDROID_NDK_ROOT=$ANDROID_SDK_ROOT/ndk/<version> -DQT_HOST_PATH=$HOME/Qt/6.11.3/macos
cmake --build build-android --target apk     # the packages of the gallery and the test host

$ANDROID_SDK_ROOT/emulator/emulator -avd <name> -no-snapshot-save -no-boot-anim &
adb devices                                  # emulator-5554 once it has started

python3 tools/compare_physics.py --android   # the same comparisons as on macOS,
python3 tools/compare_route.py --android     # run by the test host on the device
```

With `--android` (or `--android <serial>` if more than one device is connected) the
compare scripts install the test host's package
(`build-android/tests/auto/android-build/NativeExtrasTestHost.apk`, or `--apk <file>`),
start it with the test switches, wait until it has quit, fetch its CSVs over adb and
compare them as on macOS (`tools/android_host.py`). The screen has to stay on and the host
in the foreground while a test runs. Two things differ from the desktop run:

- The window is the screen. The route test's reference is computed for the screen's width
  (411 lp on a 1080 pixel wide screen at 420 dpi) and not for the 430 lp of the desktop
  run; the scroll physics take their viewport from the screen's height in the same way.
- `live-fling` runs on the device's frame clock. In the emulator that is a handful of
  irregular frames: enough to compare each frame's position with the reference, and no
  measure of how anything feels or performs on a device.

The test host's package is a debug package in every build type (the code inside is built
as `CMAKE_BUILD_TYPE` says): Qt for Android passes command-line arguments from the start
intent only to a debuggable app, and adb reads an app's files only when it is debuggable.
It is signed with the SDK's debug key by the build. To start it by hand with switches
(they are listed at the top of `tests/auto/Main.qml`):

```sh
adb install -r build-android/tests/auto/android-build/NativeExtrasTestHost.apk
adb shell am start -n org.qtproject.example.NativeExtrasTestHost/org.qtproject.qt.android.bindings.QtActivity \
  -e applicationArguments "'--shell=qtquick --tab=1 --open=3'"
```

The gallery's package is a release package, which the build leaves unsigned. Sign it with
any key (here the SDK's debug key; `apksigner` needs `JAVA_HOME`), then install and start
it. It takes no arguments, because it is not debuggable:

```sh
$ANDROID_SDK_ROOT/build-tools/<version>/apksigner sign \
  --ks ~/.android/debug.keystore --ks-pass pass:android --out NativeExtrasGallery-signed.apk \
  build-android/examples/gallery/android-build/NativeExtrasGallery.apk
adb install -r NativeExtrasGallery-signed.apk
adb shell am start -n org.qtproject.example.NativeExtrasGallery/org.qtproject.qt.android.bindings.QtActivity
```

The first start in an emulator takes about ten seconds until the first frame. Either app
is then driven from a script with adb's input commands, in pixels (logical pixels times
`adb shell wm density` / 160), and looked at with screenshots:

```sh
adb shell input tap 540 700                  # x y
adb shell input swipe 540 1600 540 800 300   # from x y, to x y, duration in ms
adb shell input keyevent KEYCODE_BACK        # the system's back
adb exec-out screencap -p > screen.png
adb logcat -s default:V                      # the app's qDebug/qWarning output
adb shell am force-stop org.qtproject.example.NativeExtrasGallery
```

### CMake options

| Option | Default | Effect |
|---|---|---|
| `NATIVEEXTRAS_BUILD_TESTS` | on when built on its own | Build the tests in `tests/auto` (needs Qt Test) |
| `NATIVEEXTRAS_BUILD_EXAMPLES` | on when built on its own | Build the gallery in `examples/gallery` |
| `NATIVEEXTRAS_DEVELOPMENT_TEAM` | empty | iOS: Apple Development team ID for signing the gallery and the test host |
| `NATIVEEXTRAS_GALLERY_BUNDLE_ID` | `com.example.nativeextras.gallery` | Bundle identifier of the gallery |
| `NATIVEEXTRAS_TEST_BUNDLE_ID` | `com.example.nativeextras.testhost` | Bundle identifier of the test host |

## Repository layout

| Path | What |
|---|---|
| `src/core`, `src/physics`, `src/navigation`, `src/shell`, `src/media`, `src/background`, `src/dialogs`, `src/menus` | The modules |
| `tests/auto` | Test host app with the comparison tests, the media session's test and the scroller's press and trackpad tests |
| `tests/manual` | Hand tests on a device (the shell's native backend, the media session, the keyboard, alerts, the glass box, the sheet, menus) |
| `tools` | Python reference of the Flutter behavior, the compare scripts, and the generators of the gallery's test tones and cover images |
| `examples/gallery` | The gallery app: one page per feature, the shell's host and example |
| `docs` | `shell.md`: the app shell, its backends and their constraints. `media.md`: the media session. `dialogs.md`, `menus.md`: alerts, the glass box, the sheet and menus. `flutter-reference.md`: the Flutter behavior the ports follow. `decisions/`: why things are the way they are |

## License

BSD 3-Clause, see [LICENSE](LICENSE). Parts are ports of Flutter (BSD 3-Clause, Copyright
2014 The Flutter Authors) and are marked in their file headers; see
[THIRD_PARTY_NOTICES.md](THIRD_PARTY_NOTICES.md). Qt is not included; it is available
under commercial and open-source licenses, and iOS apps link it statically, which has
consequences under the LGPL. Check [Qt's licensing page](https://www.qt.io/licensing/).
