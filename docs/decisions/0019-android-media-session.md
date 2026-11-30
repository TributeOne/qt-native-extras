# 0019. The Android media session uses the platform's classes and brings its own service

Status: accepted (2026-11-30)

## Context

`MediaSession` needs an Android backend: the system's media session, the media
notification with its controls, the audio focus and the "becoming noisy" event. Two things
had to be settled.

Which classes. Android has the platform's own (`android.media.session.MediaSession`,
`Notification.MediaStyle`, `AudioManager`) and the AndroidX libraries on top (Media3,
`androidx.media`). The libraries are Gradle dependencies an app would have to add to its
package; Qt's package template has none of them. The module needs nothing they add: it
plays nothing ([decision 0013](0013-media-session-without-playback.md)), and every Android
version Qt 6.8 or later runs on (9 and later) has the platform's classes.

Who owns the foreground service. An app that plays in the background needs a foreground
service of the type `mediaPlayback`; without one the system may stop the app's process
soon after it leaves the screen. The service has to show the media notification, which the
module builds, and it has nothing else to do, because the app plays in the same process.
A service is declared in the app's manifest, and a library that comes as a jar cannot add
to the manifest.

## Decision

- The backend uses only the platform's classes, in Java
  ([decision 0017](0017-java-for-android-backends.md)). No Gradle dependency.
- The module brings the service (`nativeextras.media.MediaSessionService`) and starts and
  stops it. The app's part is the manifest, as the `audio` background mode is on iOS: it
  declares the service and the two foreground service permissions, and it sets
  `android.app.background_running`, without which Qt halts the app's event loop in the
  background.
- An app that does not declare the service still gets the session, the notification and
  the commands. It is just not kept running in the background.
- The module asks for the audio focus when `playbackState` becomes `Playing`, as it
  activates the audio session on iOS, and keeps it until the session ends.

## Consequences

- An app adds the module's classes with `nativeextras_add_android_classes()`, as for the
  system back ([decision 0018](0018-android-system-back.md)); without them `available` is
  false.
- The notification's icon and the name of its channel are fixed for now (a system icon,
  "Playback"). An app that needs its own gets a way to set them when it asks.
- The roadmap said the app provides the foreground service itself. It provides the
  declaration; the class is the module's.
- Run in an emulator with Android 16 only. The buttons the notification needs before
  Android 13 are written but have not run anywhere.
