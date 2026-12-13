# Android

What the modules do on Android today, what an app has to supply, and what is open. The
bars are the Qt Quick backend's (Qt Quick Controls, Material style by default); native
Android bars are a later step of the [roadmap](roadmap.md).

Everything here was run in an emulator with Android 16 (API 36) and Qt 6.11.3. It has not
run on a real device or on an older Android yet.

## Edge to edge

Set the window's flags to `Qt.Window | Qt.ExpandedClientAreaHint` (Qt 6.9 or later), as on
iOS. The window then extends under the status bar and the gesture bar, and `AppShell`
reports what its bars cover through the same `topInset` and `bottomInset`: the Qt Quick
backend's tool bar grows by the status bar's height and its tab bar by the gesture bar's.
An app that targets Android 15 or later is drawn edge to edge by the system in any case;
the flag makes it so on older versions too.

The status bar's icons: Qt chooses light or dark ones by the system's color scheme. The
Material style's tool bar is dark in the light scheme, so the Qt Quick backend asks for
icons that fit the bar it draws there (light ones if the bar's title is light).

The Material style is light unless told otherwise, and its `System` theme is read once at
the start. To follow the system's color scheme also while the app runs, bind it, as the
gallery does (`examples/gallery/Main.qml`):

```qml
Material.theme: Application.styleHints.colorScheme === Qt.Dark ? Material.Dark : Material.Light
```

## Page transition

On Android a `PageNavigator` moves its pages like Flutter's `MaterialPageRoute` does there
(`pageTransition: PageNavigator.PlatformTransition`, the default): a pushed page fades in
while it moves a quarter of the width, the page below fades out on the page color, 450 ms;
a pop is the same backwards. There is no back swipe from the left edge: going back is the
system's. `pageTransition: PageNavigator.SlideTransition` selects the iOS transition with
its back swipe instead, and `PageNavigator.FadeTransition` selects the Android one on any
platform. The gallery's Navigation page has a button for it.

## System back

The system's back (gesture, button or key) pops the top page of the `PageNavigator` that
is visible and has a page to pop; with an `AppShell` that is the current tab's. On a first
page the system keeps the back and leaves the app. Nothing has to be called for it. A page
with `PageNavigator.canPop: false` stays and gets `popRefused()`, also a first page.

There are two ways a back reaches the navigator
([decision 0018](decisions/0018-android-system-back.md)):

- **The back key**, which is what Qt for Android delivers by default. The page is popped
  with the usual transition, after everything else in the window had its chance at the key
  (an open popup, a `Keys.onBackPressed` handler, a text field).
- **The system's back callbacks**, from Android 13 on, with the gesture's preview from
  Android 14 on: the top page follows the gesture and the system decides whether the
  gesture goes through. On a first page the system shows its own preview of leaving the
  app. The preview is Flutter's predictive back transition: the page shrinks to nine
  tenths with round corners, moves a little towards the middle and up or down with the
  finger, and shows the page below behind it; committed, it fades out, canceled, it
  returns. A gesture that begins while a page is still moving has no preview and pops
  the page when the system commits it. With `PageNavigator.SlideTransition` the preview
  moves the page like the iOS back swipe instead.

For the callbacks the app supplies two things:

1. Its own `AndroidManifest.xml` with `android:enableOnBackInvokedCallback="true"` on the
   `application` element (Qt's template sets it to `false`). The gallery's is Qt's
   template with that one change: `examples/gallery/android/AndroidManifest.xml`, set
   with `QT_ANDROID_PACKAGE_SOURCE_DIR`.
2. One CMake call that puts the modules' Java classes into the app's package:

   ```cmake
   add_subdirectory(qt-native-extras)
   target_link_libraries(myapp PRIVATE NativeExtras::Navigation)
   nativeextras_add_android_classes(myapp)
   ```

Without either, back still pops through the key, without a preview. Building the modules
for Android needs a JDK that CMake finds (`JAVA_HOME`), which Qt's Android build needs
anyway.

Things to know:

- With `PageNavigator.SlideTransition` and gesture navigation the system takes swipes
  from the screen's edges itself, so the navigator's own edge strip rarely sees them
  there. It still works with three-button navigation.
- The finger's height reaches the preview in the system's unit, physical pixels, as it
  reaches Flutter's transition: the page follows the finger up and down faster on a
  denser screen ([flutter-reference.md](flutter-reference.md), section 17.4).
- With the callbacks enabled, a back gesture does not reach a Qt Quick popup: the gesture
  never becomes a key. A back button or key closes a popup that has the focus, and pops a
  page as well if there is one to pop.
- During the preview the Qt Quick backend's tool bar keeps the old title until the page
  is popped.
- An app that shrinks its code with R8 has to keep the class
  `nativeextras.navigation.SystemBackCallback` and its native methods.

## Scrolling

A `PlatformScroller` scrolls like Flutter does on Android unless told otherwise: its
`physics` is `PlatformScroller.Platform` by default, which is `Clamping` on Android and
`Bouncing` (the iOS behavior) everywhere else. Nothing has to be set for it.

What `Clamping` is, in Flutter's terms `ClampingScrollPhysics` under a
`StretchingOverscrollIndicator` (the defaults of a Material 3 app; see
[flutter-reference.md](flutter-reference.md), sections 10 to 16):

- A drag moves the content 1:1 from its first event: no start threshold, no friction.
- The content stops at its edges. It never scrolls past them and does not bounce.
- A fling follows Android's fling distance (Flutter's `ClampingScrollSimulation`), from the
  velocity of Flutter's least-squares tracker. A swipe on a running fling adds no momentum.
- A drag past an edge, or a fling into one, stretches the content instead, by Flutter's
  amounts: up to 3.2 % for a drag over a whole viewport, about 1.9 % at most for a fling.
  The stretch recedes by a spring within about 0.4 s when the finger lifts or moves back.
- Taps, the touch slop, the edge strip of the back gesture and a touch stopping a fling
  are the same for both behaviors.

`physics: PlatformScroller.Bouncing` gives a list the iOS behavior on Android as well, and
`Clamping` gives the Android one on iOS or the desktop; the gallery's Scroll physics page
has a button in the bar to try all three on one device.

Things to know:

- **How the stretch is drawn.** Flutter has two ways: with its Impeller renderer, which is
  what it uses on Android, a shader that stretches the picture unevenly (most at the edge
  the content is pulled from); without it a plain scale around that edge, which Flutter
  itself calls an approximation. This port draws the plain scale, on the list's content
  item. Both show the same thing at the two edges of the list; in between they differ by
  up to 5 logical pixels at full stretch on a 932 pixel high list. The shader is not
  ported.
- The stretched content reaches up to 3.2 % of the list's height beyond its far edge. A
  list that does not fill the window should have `clip: true`.
- What scrolls is the list's content item. Things that belong to the list but not to its
  content (a `ScrollIndicator`, an item parented to the list itself) are not stretched.
- Flutter takes the touch slop from the Android system (commonly 8 logical pixels). The
  scroller uses Flutter's own 18 on every platform, also for `Clamping`.
- It was compared with the reference by numbers, on macOS and in the emulator. Nobody has
  scrolled it with a finger on a device yet, and it was not compared with a native Android
  list.

## Media session

`MediaSession` has an Android backend: the system's media session, the media notification,
the audio focus and the "becoming noisy" event. What the app's manifest needs to play in
the background is in [media.md](media.md#android).

## Tests

`tools/compare_physics.py --android` and `tools/compare_route.py --android` run the
comparison tests in the test host on an emulator or a device; the README's "Build and
test" section has the commands and how to drive the gallery from a script. An emulator
shows function and looks. It says nothing about feel or frame rate.

## Open

- A real device: feel, frame rate, the gesture's preview under a real finger, and the
  page transition's frame rate (a fading page is drawn into a texture first).
- Scrolling on a real device: the fling and the stretch under a finger, next to a native
  list and to a Flutter app; whether the plain scale is good enough or the shader has to
  be ported; the system's touch slop.
- Android 13, 14 and 15, and versions before 13 (key path only). Three-button navigation.
- The media session on a device: sound, a real headset, a real call, the lock screen, and
  the notification's buttons on Android 12 and older.
- The test host aborts when it quits on Android, after its results are written
  (`pthread_mutex_lock called on a destroyed mutex` in a render thread). The cause is not
  known yet.
