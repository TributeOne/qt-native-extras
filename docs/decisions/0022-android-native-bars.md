# 0022. Native bars on Android are Material's views, for apps that add the library

Status: accepted (2026-12-03)

## Context

On iOS the shell shows the system's own bars over the Qt content
([decision 0002](0002-native-components-over-qt-content.md)). The reason there is hard:
the bars are made of Liquid Glass, which Qt cannot draw.

Android is different in three ways.

- The system has no bars of its own for an app. The navigation bar, the top app bar and
  the search that users know from Android apps come from Google's Material library,
  which each app builds into its package. Their look follows the library's version, not
  the device's.
- These bars are opaque. Nothing in them is out of Qt's reach as a drawing.
- The library exists twice: as views (Material Components for Android, Java) and for
  Jetpack Compose (Kotlin). Compose would bring the Kotlin Gradle plugin into every app,
  which [decision 0017](0017-java-for-android-backends.md) rules out.

What the Qt Quick backend shows on Android today is Qt Quick Controls in Qt's Material
style: a `TabBar` at the bottom and a `ToolBar` at the top. Qt Quick Controls has no
control for Material 3's navigation bar or its search, so the shell does not look like a
current Android app. Drawing those by hand in QML would be an imitation, which the
project does not do (CONTRIBUTING.md, Scope).

What the views would bring that Qt Quick Controls does not: the Material 3 components
themselves with their motion and ripple, the system's dynamic color through the
library's themes, TalkBack on real views, and a search field that is Android's own text
field (keyboard, selection handles, autofill).

What they cost:

- A Gradle dependency. The views library (1.14.0, May 2026) pulls AppCompat and about
  twenty AndroidX libraries; its own archive is 2.5 MB before shrinking. Qt's package
  template depends on `androidx.core` only, so the app has to supply its own
  `build.gradle`. The media backend avoided exactly this
  ([decision 0019](0019-android-media-session.md)); there the platform had the classes,
  here it does not.
- The module's Java classes can no longer be compiled against the platform alone, as
  `nativeextras_android_backend` does it now. They need the library at compile time,
  so the app's Gradle build compiles them.
- A third shell backend to keep in step with the other two.

A spike outside the repo tried the four things the plan rests on, in an emulator with
Android 16, Qt 6.11.3 and the library's version 1.14.0:

- Views over Qt. A top app bar and a navigation bar, added to Qt's activity with
  `addContentView`, lie over Qt's surface. A tap on a bar stays in the bar, a tap or a
  drag between the bars reaches the Qt Quick list beneath.
- The theme. The views get the library's theme (`Theme.Material3.DynamicColors.DayNight`)
  through a `ContextThemeWrapper`; Qt's activity and the app's theme stay as they are.
  The bars start dark in the dark color scheme. They do not follow a change while the
  app runs, because Qt's activity handles that change itself: the backend has to build
  its views again then.
- The build. A Java class that uses the library compiles in the app's Gradle build when
  its source lies in the `src` directory of the app's Android build directory. The
  CMake function that puts it there is not written yet.
- The size. The release package for one ABI grew from 41.8 MB to 48.0 MB, not shrunk.

Not tried: the search and its text input, TalkBack, dynamic color (the emulator shows
the default palette), bars that move with a page transition, and a real device.

## Decision

- The shell gets a native backend on Android made of the Material library's views:
  navigation bar, top app bar and search, over the Qt content as on iOS.
- It is opt-in by the package. An app that adds the library and the module's classes
  gets the native bars; any other app keeps the Qt Quick backend, with no dependency
  added. The shell finds out at run time, as the media session does with its classes.
- Views, not Compose, and Java, as decision 0017 says.

## Consequences

- An app that wants the native bars supplies a `build.gradle` with the dependency; the
  documentation shows it, as it shows the manifest entries of the media session.
- The look of the native bars depends on the library version the app builds with. The
  module states the version it was tested with.
- The Qt Quick backend stays plain on Android. It is not tuned to look like Material 3.
- Dynamic color, TalkBack and the search field's text input are the native backend's;
  the Qt Quick backend has what Qt Quick Controls has.

## Alternatives

- No native backend on Android: no dependency and no third backend, but the shell keeps
  looking like Qt's Material style, and that cannot be improved without imitating.
- Compose: Google's main line of work, but Kotlin in every app.
- The platform's own widgets (`android.widget.Toolbar`): no dependency, but the platform
  has no bottom navigation and no Material 3.
