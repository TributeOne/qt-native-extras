# Android

What the modules do on Android today, what an app has to supply, and what is open. The
bars are the Qt Quick backend's (Qt Quick Controls, Material style by default); native
Android bars and Android's scroll physics and page transition are later steps of the [roadmap](roadmap.md).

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

## System back

The system's back (gesture, button or key) pops the top page of the `PageNavigator` that
is visible and has a page to pop; with an `AppShell` that is the current tab's. On a first
page the system keeps the back and leaves the app. Nothing has to be called for it.

There are two ways a back reaches the navigator
([decision 0018](decisions/0018-android-system-back.md)):

- **The back key**, which is what Qt for Android delivers by default. The page is popped
  with the usual transition, after everything else in the window had its chance at the key
  (an open popup, a `Keys.onBackPressed` handler, a text field).
- **The system's back callbacks**, from Android 13 on, with the gesture's preview from
  Android 14 on: the top page follows the gesture and the system decides whether the
  gesture goes through. On a first page the system shows its own preview of leaving the
  app. Until the Android page transition is ported, the preview moves the page like the
  iOS back swipe.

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

- With gesture navigation the system takes swipes from the screen's edges itself, so the
  navigator's own edge strip rarely sees them there. It still works with three-button
  navigation.
- With the callbacks enabled, a back gesture does not reach a Qt Quick popup: the gesture
  never becomes a key. A back button or key closes a popup that has the focus, and pops a
  page as well if there is one to pop.
- During the preview the Qt Quick backend's tool bar keeps the old title until the page
  is popped.
- An app that shrinks its code with R8 has to keep the class
  `nativeextras.navigation.SystemBackCallback` and its native methods.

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

- A real device: feel, frame rate, the gesture's preview under a real finger.
- Android 13, 14 and 15, and versions before 13 (key path only). Three-button navigation.
- The media session on a device: sound, a real headset, a real call, the lock screen, and
  the notification's buttons on Android 12 and older.
- The test host aborts when it quits on Android, after its results are written
  (`pthread_mutex_lock called on a destroyed mutex` in a render thread). The cause is not
  known yet.
