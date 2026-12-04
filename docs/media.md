# The media session (`NativeExtras.Media`)

`MediaSession` is the app's entry in the system's media controls: what the lock screen
and Control Center show as now playing, their buttons and the buttons of headphones, and
the audio session with its interruptions. It never plays audio
([decision 0013](decisions/0013-media-session-without-playback.md)): the app plays with
a player or an audio engine of its own, mirrors what it plays into the session and
follows the session's signals.

Backends: iOS, Android and macOS. Everywhere else `available` is false and a session does
nothing; its properties can still be set, so an app needs no platform checks.

Status: new. The platform-independent part is covered by an automated test
(`tests/auto/mediasessiontest.cpp`). The iOS backend builds; it keeps the adapters and the
interruption and route-change mapping that ran on a device in the experiment, but in
this form it has not been run on a device yet. Its hand test is `tests/manual/media.md`. The
Android backend was run in an emulator with Android 16, not yet on a device or on an older
Android. The macOS backend was run on macOS 15 with the gallery's Media page under the
control of a script: the system's Now Playing took the item, its cover image, the state
and the position, and commands sent through the system arrived. Its hand test (Control
Center, the media keys, a headset) has not been done yet.

## Interface

```qml
import NativeExtras.Media

MediaSession {
    active: true                          // the app wants to be the system's now-playing app

    metadata.title: player.title
    metadata.artist: player.artist
    metadata.album: player.album
    metadata.artwork: "qrc:/covers/cover.png"
    metadata.duration: player.duration    // ms, 0 = unknown

    playbackState: player.playing ? MediaSession.Playing : MediaSession.Paused
    position: player.position             // ms

    canGoNext: queue.hasNext
    canGoPrevious: queue.hasPrevious
    canSeek: true

    onPlayRequested: player.play()
    onPauseRequested: player.pause()
    onNextRequested: queue.next()
    onPreviousRequested: queue.previous()
    onSeekRequested: position => player.seek(position)

    onInterrupted: player.pause()                         // e.g. a phone call
    onInterruptionEnded: shouldResume => { if (shouldResume) player.play() }
    onOutputDisconnected: player.pause()                  // headphones unplugged
}
```

| Property | Type | Default | Meaning |
|---|---|---|---|
| `available` | bool, read-only | | The system has a backend here. |
| `active` | bool | `false` | The app wants to be the system's now-playing app. While false nothing is shown and no signal arrives. |
| `metadata.title`, `.artist`, `.album` | string | empty | The item that plays. |
| `metadata.artwork` | url | empty | The item's image: a local file or a resource (`file:`, `qrc:`). The module loads it. Network and `image:` URLs are not loaded. |
| `metadata.duration` | ms | `0` | The item's length; 0 for unknown. |
| `playbackState` | `Stopped`, `Playing`, `Paused` | `Stopped` | What the app's player does. |
| `position` | ms | `0` | Where the app's player is. |
| `canGoNext`, `canGoPrevious`, `canSeek` | bool | `false` | What the app can do. The system's controls for the others are disabled, and their commands do not arrive. |

| Signal | When |
|---|---|
| `playRequested()`, `pauseRequested()` | The system's play or pause button. A play/pause toggle (a headset's button) arrives as the one that fits `playbackState`: pause while `Playing`, play otherwise. |
| `nextRequested()`, `previousRequested()` | The system's next or previous button. |
| `seekRequested(position)` | The system's position slider; `position` in ms, within 0 and the duration. |
| `interrupted()` | Something else took the audio (a phone call, another app). On iOS the system has silenced the app's audio; on Android the app has to pause. Never on macOS. |
| `interruptionEnded(shouldResume)` | The interruption is over; `shouldResume` says whether the system suggests to play on. Never on macOS. |
| `outputDisconnected()` | The output the audio played on is gone (headphones unplugged). Apps pause here. Never on macOS. |

The session changes none of its properties by itself. A signal asks; the app acts on its
player, and the properties follow from the player's state.

## What the app does itself

- It plays the audio.
- It keeps `playbackState` true to its player, including after `interrupted()` (the
  system has stopped the audio; set the state to `Paused`).
- iOS: it declares the `audio` background mode (`UIBackgroundModes` in `Info.plist`, see
  `examples/gallery/ios/Info.plist.in`). Without it the audio stops when the app leaves
  the foreground.
- iOS: it leaves the audio session's category and activation to the module (see below),
  or leads the audio session itself through `AudioSession`.
- Android: it adds the module's Java classes to its package and, to play in the
  background, declares the module's service in its manifest (see below).
- Android: it pauses its player on `interrupted()`. The system does not silence the
  app there; it only tells it.

## Position

`position` may be bound to a player's position that changes many times per second. The
system does not get a stream of updates: it is told a position together with the state
and counts on by itself while the state is `Playing`.

The system is told the position

- when `playbackState` changes,
- when the metadata changes (another item or another duration),
- after a seek command from the system, whatever the app did with it,
- when the session becomes the one shown, and
- when `position` is set to a value that is 500 ms or more away from the position the
  system has extrapolated by then from what it was told last (a seek in the app, a
  stalled player, drift).

Changes in one pass of the event loop are sent together, once. Between two values of
`position` the module extrapolates in the same way, so an app that sets `position` only
when it starts and seeks is shown correctly, too.

## Several sessions

The system shows one session: of the active ones, the one that became active last. Only
it receives signals. When it becomes inactive or is destroyed, the one that became
active before it is shown again.

## iOS

- Shown through `MPNowPlayingInfoCenter`, commands from `MPRemoteCommandCenter`.
- Audio session: when the first session becomes active the module sets the category
  to playback, not mixed with other apps' audio. Each change of `playbackState` to
  `Playing` activates the audio session; that makes the app the system's now-playing app
  and, with the `audio` background mode, keeps it running in the background. The module
  never deactivates the audio session.
- The activation runs off the main thread (it blocks for tens of milliseconds) and
  completes shortly after `playbackState` was set. An engine that needs an active audio
  session before it starts cannot count on it yet at that moment: such an app leads the
  session itself ([The audio session](#the-audio-session-audiosession)).
- The system's stop command arrives as `pauseRequested()`.
- `Stopped` is shown like `Paused`.
- With the environment variable `NATIVEEXTRAS_MEDIA_LOG` set, the module logs what Now
  Playing holds after each change.

## Android

- Shown through the platform's `MediaSession` and a notification in the media style; the
  system's media controls (notification shade, lock screen), headsets and other
  controllers send their commands to the session. Only the platform's classes are used;
  the app needs no library
  ([decision 0019](decisions/0019-android-media-session.md)).
- The backend is Java code that has to be in the app's package. One CMake call adds it:

  ```cmake
  nativeextras_add_android_classes(myapp)
  ```

  Without it `available` is false.
- To play in the background the app's `AndroidManifest.xml` needs three things; the
  gallery's has them (`examples/gallery/android/AndroidManifest.xml`):

  ```xml
  <uses-permission android:name="android.permission.FOREGROUND_SERVICE" />
  <uses-permission android:name="android.permission.FOREGROUND_SERVICE_MEDIA_PLAYBACK" />

  <!-- in the activity: Qt halts the app's event loop in the background without it -->
  <meta-data android:name="android.app.background_running" android:value="true" />

  <!-- in the application -->
  <service android:name="nativeextras.media.MediaSessionService"
           android:foregroundServiceType="mediaPlayback"
           android:exported="false" />
  ```

  The module starts the service when `playbackState` becomes `Playing` and lets it go
  when playback pauses; the notification stays as long as the session is active. Without
  the service everything works while the app is on screen, and the system may stop the
  app soon after it leaves. Without `android.app.background_running` the commands arrive
  only when the app is on screen again. With it, Qt's documentation warns, the app must
  not draw while it is suspended.
- Audio focus: each change of `playbackState` to `Playing` asks for the focus if the app
  does not hold it; the module keeps it until the session becomes inactive. Losing it is
  `interrupted()`; getting it back after a loss that was only for a while (a phone call)
  is `interruptionEnded(true)`. A loss for good (another app plays) has no end. If the
  focus is refused (a call is going on), `interrupted()` follows the change to `Playing`.
  While another app only needs the volume lowered, the system does that itself and
  nothing is reported.
- `outputDisconnected()` is the system's "becoming noisy" event, reported while the state
  is `Playing`.
- The system's stop command arrives as `pauseRequested()`.
- The notification needs no notification permission. Its icon and the name of its channel
  ("Playback") are fixed for now, and it uses the notification id `0x4e454d`.
- The artwork is scaled down to 1024 pixels on its longer side.
- Before Android 13 the system's controls show the notification's own buttons (previous,
  play or pause, next; no position slider). That part has not run anywhere yet.
- An app that shrinks its code with R8 has to keep the classes in `nativeextras.media`
  and their native methods.

## macOS

- Shown through `MPNowPlayingInfoCenter` (Now Playing in Control Center and in the menu
  bar), commands from `MPRemoteCommandCenter`: the buttons of Now Playing, the media keys
  of the keyboard, headsets.
- macOS has no audio session. The module sets up and activates nothing, and the app
  declares nothing: no key in `Info.plist`, no entitlement.
- In place of an audio session the system is told the state: `playbackState` goes to
  `MPNowPlayingInfoCenter` as it is, `Stopped` included.
- The system's controls show the app that started to play last. A session that is active
  but has not played yet did not take them over from another app (seen on macOS 15).
- `interrupted()`, `interruptionEnded()` and `outputDisconnected()` are never emitted.
  macOS takes the audio from no app: apps play at the same time, also during a call. And
  when an output goes away the system moves the audio to another one; the module does not
  watch the outputs.
- The system's stop command arrives as `pauseRequested()`.
- With the environment variable `NATIVEEXTRAS_MEDIA_LOG` set, the module logs what Now
  Playing holds after each change, and the commands that arrive.

## The audio session (`AudioSession`)

For an app whose own audio engine decides when the audio session has to be active and
needs the system's answer before it starts its output
([decision 0024](decisions/0024-app-led-audio-session-and-background-time.md)). C++ only,
one object per process:

```cpp
#include <audiosession.h>

using NativeExtras::AudioSession;

AudioSession *session = AudioSession::instance();
session->setControl(AudioSession::Control::App);   // before the first MediaSession is active

AudioSession::Result result = session->setCategory(AudioSession::Mixing::Exclusive);
if (result.ok)
    result = session->activate();
if (!result.ok)
    qWarning() << "no audio session:" << result.code << result.text;
```

| Function | Meaning |
|---|---|
| `setControl(Control)` | `Module` (the default): an active `MediaSession` sets the category and activates, as described under iOS. `App`: it does neither; Now Playing, the commands, `interrupted()`, `interruptionEnded()` and `outputDisconnected()` work as before. |
| `setCategory(Mixing)` | The playback category, `Exclusive` (other apps' audio stops when the session becomes active) or `MixWithOthers`. Does not activate. |
| `activate()` | Activates the session and answers with the system's result. |
| `isOtherAudioPlaying()` | Whether another app plays right now. |
| `outputVolume()` | The system's output volume, 0 to 1, as a `std::optional<double>`. |

| Signal | When |
|---|---|
| `mediaServicesReset()` | The system's media services were reset: the category is gone and the session is inactive. An app that leads sets its category again and activates anew. |
| `outputVolumeChanged(volume)` | The output volume changed (hardware buttons, Control Center). |

- `Result` holds `ok`, `code` and `text`. On an error `code` is the code of the system's
  `NSError` as it is (for example 560557684, "cannot interrupt others") and `text` its
  description.
- Threads: every function may be called from any thread, the main thread included.
  `setCategory()` and `activate()` block their caller until the system has answered: an
  activation takes tens of milliseconds, the first one of a process more. The signals are
  emitted on the thread of the application object.
- Set `Control::App` before the first `MediaSession` becomes active. A category the module
  has set by then stays until the app sets its own.
- With `Control::App` the app is the system's now-playing app only once it has activated
  the session and plays; the module no longer does that for it.
- The module never deactivates the audio session, and `AudioSession` has no call for it.
- Output volume: observing starts when the first receiver connects to
  `outputVolumeChanged`, and the volume at that moment arrives as a first signal, so
  nothing is lost between a read and the first change. iOS reports changes only while the
  audio session is active. For the same reason a value read while the session is inactive
  may be out of date; the system does not tell the two apart, so `outputVolume()` has a
  value on iOS at all times.
- Frameworks on iOS: AVFAudio (part of AVFoundation, which the module links anyway).
- Other platforms have no audio session of the app: `setCategory()` and `activate()`
  answer ok and do nothing, `isOtherAudioPlaying()` is false, `outputVolume()` has no
  value and no signal comes.

Status: new. The iOS backend builds and links; it has not been run on a device from this
repo. What the class does without an audio session is covered by an automated test
(`tests/auto/audiosessiontest.cpp`).

## Setting the system's volume (`SystemVolume`)

```cpp
#include <systemvolume.h>

NativeExtras::SystemVolume::set(0.5);   // 0 to 1, from the main thread
```

For an app that another device controls: that device changes the phone's volume, and the
hardware buttons have to move the same value, which the app's own gain cannot do.

**This is not a documented interface of iOS**
([decision 0025](decisions/0025-system-volume-through-the-volume-view.md)). iOS offers
none for setting the volume. The call moves the slider inside an `MPVolumeView` that the
module puts into the app's window, out of sight. It has changed between iOS versions and
can stop working with any of them.

- The call answers whether there was something to move: false without a window, and false
  when the system's view has no slider (the simulator). Whether the volume changed shows
  in `AudioSession::outputVolumeChanged()`.
- The first call puts the view into the window and moves the slider a moment later, when
  the view has taken the system's volume. Calls during that moment answer true and replace
  the value: the slider goes to the one asked for last.
- The view stays in the window from the first call on. While it is there the system does
  not show its own volume overlay when the volume changes.
- Frameworks on iOS: MediaPlayer and UIKit (the module links both anyway).
- Other platforms: the call does nothing and answers false.

Status: new. It builds and links; it has not been run on a device from this repo.
