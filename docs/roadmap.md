# Roadmap

Where the project is heading and in which order. It is a plan, not a promise: a step is
taken when an app needs it ([decision 0005](decisions/0005-scope-driven-by-real-apps.md)),
and the order follows the first app's needs, which is mobile first.

Every step keeps the existing rule: one interface per feature, one backend per platform
([decision 0004](decisions/0004-one-interface-per-feature.md)), and the platform's own
component wherever the platform has one users know
([decision 0002](decisions/0002-native-components-over-qt-content.md)).

## Where it stands

| Module | iOS | Android | macOS | Linux | Windows |
|---|---|---|---|---|---|
| Physics (scroll) | iOS physics, verified | Android physics with the stretch, verified; iOS physics on request | – | – | – |
| Navigation (page transitions) | iOS transition, verified | Android transition with predictive back, verified; iOS transition selectable | – | – | – |
| Shell (bars, search) | native on iOS 26 and 27 | Qt Quick backend | Qt Quick backend | Qt Quick backend | Qt Quick backend |
| Media (media session) | native | native | native | – | – |
| Media (audio session led by the app, system volume) | native, not yet run on a device | – | – | – | – |
| Background (background time) | native, not yet run on a device | – | – | – | – |
| Dialogs (alerts) | native, not yet run by hand | Qt Quick backend | native, not yet run by hand | Qt Quick backend | Qt Quick backend |
| Dialogs (glass box) | native on iOS 26 and later, run on an iPhone with iOS 27.2 with injected touches, not yet run by hand | Qt Quick backend on request | Qt Quick backend on request | Qt Quick backend on request | Qt Quick backend on request |
| Dialogs (sheet) | native on iOS 26 and later, run on an iPhone with iOS 27.2 with injected touches and touches sent through UIKit from a test build, not yet run by hand | Qt Quick backend on request | Qt Quick backend on request | Qt Quick backend on request | Qt Quick backend on request |
| Menus (popup menus) | Qt Quick backend | Qt Quick backend | native through Qt, not yet run by hand | Qt Quick backend | Qt Quick backend |

"Qt Quick backend" means plain Qt Quick Controls, which is not yet tested on Linux or
Windows. "–" means the module compiles nowhere else or does nothing there.

## 1. Android: foundation

Built and run in an emulator with Android 16 ([docs/android.md](android.md)). Open: a
real device, for feel and frame rate, and Android versions before 16.

- Build the gallery for Android and run it in the emulator, with the Qt Quick backend.
- Edge to edge: content under the status bar and the gesture bar, insets reported through
  the same `AppShell` insets as on iOS.
- The system back gesture pops the `PageNavigator`, including the predictive back preview
  where the system offers it.
- A way to run the automated comparison tests and to drive the gallery in the emulator.

## 2. Android: media session

Built and run in an emulator with Android 16 ([media.md](media.md#android),
[decision 0019](decisions/0019-android-media-session.md)). Open: a real device (the hand
test in `tests/manual/media.md`) and Android versions before 16.

- Backend for `MediaSession` on Android: the system media session, the media notification
  with its controls, audio focus (interruptions) and the "becoming noisy" event
  (headphones unplugged), behind the existing interface.
- What the app must provide itself (the declaration of the foreground service that runs
  while playing) is documented like the `audio` background mode on iOS.

## 3. Android: scroll physics and page transitions

- Port Flutter's Android scroll behavior (clamping physics with the stretch overscroll)
  and its Android page transition, verified against the Python reference like the iOS
  ports.
- The scroller and `PageNavigator` then choose the platform's behavior by default, with
  the other one selectable. The scroller was called `BouncingScroller` and is now
  `PlatformScroller` ([decision 0021](decisions/0021-rename-the-scroller.md)).

Scroll physics: ported and compared with the Python reference, on macOS and in an emulator
with Android 16 ([android.md](android.md#scrolling), [flutter-reference.md](flutter-reference.md)
sections 10 to 16). `PlatformScroller.physics` chooses the behavior: `Platform` (the
default: Android's on Android, the iOS one elsewhere), `Bouncing` or `Clamping`. Open: a
real device, for feel and frame rate; the stretch is drawn as Flutter's plain scale, not
as the shader Flutter uses on a device; and the system's touch slop.

Page transitions: done in an emulator with Android 16. `PageNavigator.pageTransition`
(`PlatformTransition`, `SlideTransition`, `FadeTransition`) chooses between the iOS
transition and Flutter's Android transition with its predictive back transition; the
default is the platform's. Checked against the reference like the iOS port
([flutter-reference.md](flutter-reference.md), section 17). Open: a real device, and
Android 14 and 15.

## 4. Android: native bars

- A native backend for `AppShell` on Android with the platform's own Material
  components (navigation bar, top app bar, search), over the Qt content, as on iOS.
- These components come from a library built into the app, not from the system.
  [Decision 0022](decisions/0022-android-native-bars.md) settles it: the backend is made
  of the Material library's views, for apps that add the library. A spike outside the
  repo showed that it works.

Decided, not built. The backend is put off until an app needs it.

## 5. Desktop: media session

The macOS backend is built and was run on macOS 15 under the control of a script
([media.md](media.md#macos)). Open: its hand test in `tests/manual/media.md` (Control
Center, the media keys, a headset), and Linux and Windows.

- macOS backend (the system's Now Playing; works on current macOS, no Liquid Glass
  needed).
- Linux backend over MPRIS, tested with KDE Plasma.
- Windows backend over the system media transport controls.

## 6. Desktop: shell

- On KDE Plasma the platform's components are Qt's own (Kirigami and the Breeze style),
  so the Qt Quick backend is the native one there; the work is to make sure it picks up
  the desktop's style and fits a window instead of a phone screen.
- macOS 26 has Liquid Glass and a different window structure (sidebar, toolbar). A design
  decision comes first; development needs macOS 26, in a virtual machine or on the host.

## Testing

- iOS: real devices (the simulator cannot run Qt's kit on iOS 26, see the README).
- Android: the emulator for function and looks; a real device for feel and frame rate
  before a step counts as done.
- Linux and macOS 26: virtual machines.
