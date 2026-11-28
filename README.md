# qt-native-extras

Add-on modules for Qt Quick (C++/QML) that make an app feel at home on a phone: iOS-style
scroll physics, page transitions with a back swipe that follows the finger, and the
system's media controls. Each module is a static library with a QML module; an app links
only the ones it wants.

**Status: early, step 1 of 4.** The modules were extracted from a working experiment and
are checked numerically against a reference, but the APIs are not stable, nothing is
packaged, and only macOS (tests) and an iOS device build have been verified. Native iOS
bars and a gallery app are planned for later steps.

This project is not affiliated with or endorsed by The Qt Company or Google. Qt is a
trademark of The Qt Company; Flutter is a trademark of Google LLC.

## Modules

| QML module | Link target | What it has |
|---|---|---|
| `NativeExtras.Core` | `NativeExtras::Core` | `FrameClock` (C++: one tick per rendered frame with a sub-millisecond time, shared by all animations here) and `FrameLog` (QML singleton: frame rate and frame phases per run of frames) |
| `NativeExtras.Physics` | `NativeExtras::Physics` | `BouncingScroller`: scrolls a `Flickable`/`ListView` with iOS bounce, fling and gesture rules, a port of Flutter's `BouncingScrollPhysics` |
| `NativeExtras.Navigation` | `NativeExtras::Navigation` | `PageNavigator`: a page stack with the iOS push/pop transition and an interactive back swipe, a port of Flutter's `CupertinoPageRoute` |
| `NativeExtras.Media` | `NativeExtras::Media` | `SystemMedia` (QML singleton): lock screen, Control Center, remote commands and audio session on iOS; a stub elsewhere. Still shaped by the demo it came from (it plays bundled test tones) |

Dependencies: Core ← Physics ← Navigation. Media stands alone. Linking a module brings the
ones it depends on.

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

            // PageNavigator looks for a property with this name (back swipe, touch rules)
            readonly property BouncingScroller scroller: BouncingScroller {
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
- `BouncingScroller` takes every touch over its target: rows get `tapped(x, y)`; controls
  inside the list get no touches. One finger at a time.
- iOS: use CMake's Xcode generator. The iOS backends are Objective-C++ and Swift; a
  project that adds this one with `add_subdirectory()` should call
  `enable_language(OBJCXX Swift)` in its top-level `CMakeLists.txt`.
- `SystemMedia` needs the `audio` background mode in the app's `Info.plist` to keep
  playing in the background (see `tests/auto/ios/Info.plist.in`).

## Build and test

Requirements: Qt 6.8 or later (developed with 6.11.3), CMake 3.21 or later, Ninja,
Python 3; for iOS, Xcode. The paths below assume Qt in `~/Qt/6.11.3`.

### macOS

```sh
~/Qt/6.11.3/macos/bin/qt-cmake -S . -B build-macos -G Ninja -DCMAKE_BUILD_TYPE=Release
cmake --build build-macos

python3 tools/compare_physics.py    # scroll physics vs. the Flutter reference
python3 tools/compare_route.py      # page transitions and back swipe vs. the reference
python3 tools/flutter_ref.py selftest
```

Both compare scripts start the test host
(`build-macos/tests/auto/NativeExtrasTestHost.app`, or `--app <binary>`) with a test
switch and exit with 0 when every scenario is within its limit. The test code lives in
`tests/auto` and is not part of the libraries.

### iOS (device build)

```sh
~/Qt/6.11.3/ios/bin/qt-cmake -S . -B build-ios -G Xcode \
  -DCMAKE_OSX_SYSROOT=iphoneos -DCMAKE_OSX_ARCHITECTURES=arm64 \
  -DQT_HOST_PATH=$HOME/Qt/6.11.3/macos
xcodebuild -project build-ios/NativeExtras.xcodeproj -scheme NativeExtrasTestHost \
  -configuration Release -sdk iphoneos -destination generic/platform=iOS \
  CODE_SIGNING_ALLOWED=NO build
```

To install on a device, drop `CODE_SIGNING_ALLOWED=NO` and pass your own
`-DNATIVEEXTRAS_DEVELOPMENT_TEAM=<team id>` and
`-DNATIVEEXTRAS_TEST_BUNDLE_ID=<com.yourdomain.testhost>`.

### CMake options

| Option | Default | Effect |
|---|---|---|
| `NATIVEEXTRAS_BUILD_TESTS` | on when built on its own | Build the test host in `tests/auto` |
| `NATIVEEXTRAS_BUILD_EXAMPLES` | on when built on its own | Reserved for the gallery (no examples yet) |

## Repository layout

| Path | What |
|---|---|
| `src/core`, `src/physics`, `src/navigation`, `src/media` | The modules |
| `tests/auto` | Test host app and the comparison tests |
| `tests/manual` | Reserved for hand tests on a device |
| `tools` | Python reference of the Flutter behavior and the compare scripts |
| `examples/gallery` | Placeholder for the gallery app |
| `docs` | `flutter-reference.md`: the Flutter behavior the ports follow |

## License

BSD 3-Clause, see [LICENSE](LICENSE). Parts are ports of Flutter (BSD 3-Clause, Copyright
2014 The Flutter Authors) and are marked in their file headers; see
[THIRD_PARTY_NOTICES.md](THIRD_PARTY_NOTICES.md). Qt is not included; it is available
under commercial and open-source licenses, and iOS apps link it statically, which has
consequences under the LGPL. Check [Qt's licensing page](https://www.qt.io/licensing/).
