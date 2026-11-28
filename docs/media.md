# The media session (`NativeExtras.Media`)

`MediaSession` is the app's entry in the system's media controls: what the lock screen
and Control Center show as now playing, their buttons and the buttons of headphones, and
the audio session with its interruptions. It never plays audio
([decision 0013](decisions/0013-media-session-without-playback.md)): the app plays with
a player or an audio engine of its own, mirrors what it plays into the session and
follows the session's signals.

Backends: iOS. Everywhere else `available` is false and a session does nothing; its
properties can still be set, so an app needs no platform checks.

Status: new. The platform-independent part is covered by an automated test
(`tests/auto/mediasessiontest.cpp`). The iOS backend builds; it keeps the adapters and the
interruption and route-change mapping that ran on a device in the experiment, but in
this form it has not been run on a device yet. Its hand test is `tests/manual/media.md`.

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
| `interrupted()` | Something else took the audio (a phone call, another app). The system has silenced the app's audio. |
| `interruptionEnded(shouldResume)` | The interruption is over; `shouldResume` says whether the system suggests to play on. |
| `outputDisconnected()` | The output the audio played on is gone (headphones unplugged). Apps pause here. |

The session changes none of its properties by itself. A signal asks; the app acts on its
player, and the properties follow from the player's state.

## What the app does itself

- It plays the audio.
- It keeps `playbackState` true to its player, including after `interrupted()` (the
  system has stopped the audio; set the state to `Paused`).
- iOS: it declares the `audio` background mode (`UIBackgroundModes` in `Info.plist`, see
  `examples/gallery/ios/Info.plist.in`). Without it the audio stops when the app leaves
  the foreground.
- iOS: it leaves the audio session's category and activation to the module (see below).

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
  never deactivates the audio session. There is no property for a mixing session yet.
- The activation runs off the main thread (it blocks for tens of milliseconds) and
  completes shortly after `playbackState` was set. An engine that needs an active audio
  session before it starts cannot count on it yet at that moment.
- The system's stop command arrives as `pauseRequested()`.
- `Stopped` is shown like `Paused`.
- With the environment variable `NATIVEEXTRAS_MEDIA_LOG` set, the module logs what Now
  Playing holds after each change.
