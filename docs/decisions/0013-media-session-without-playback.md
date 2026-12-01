# 0013. The media module is a system media session and does not play audio

Status: accepted (2026-11-28)

## Context

In the experiment the media code played bundled test tones itself and showed them on the
lock screen. An app, however, has its own way of playing audio: a player of its choice or
an audio engine of its own. The first app using these modules plays through its own
engine. What every such app lacks in Qt is the connection to the system: what is shown as
now playing, the buttons on the lock screen, in Control Center and on headphones, and the
audio session with its interruptions.

## Decision

`NativeExtras.Media` offers a media session and nothing else:

- The app plays the audio. The module never does.
- The app tells the session what is playing (metadata, state, position, which commands are
  possible). The session shows it to the system.
- The system's commands (play, pause, next, previous, seek) and events (interruption,
  output device gone) come back to the app as signals. The app decides what to do.
- On iOS the module also configures and activates the audio session, because the system
  shows an app as now playing only while its session plays.

The type is called `MediaSession`, the established term for this on Android and the web.
The split follows Flutter's `audio_service`/`audio_session` on one side and players on
the other.

## Consequences

- The interface maps to MPNowPlayingInfoCenter and MPRemoteCommandCenter (iOS, macOS),
  MediaSession (Android), MPRIS (Linux) and the system media transport controls (Windows);
  the iOS, Android and macOS backends exist so far.
- The gallery needs a small tone player of its own to demonstrate the session. It belongs
  to the example, not to the module.
- A playback module would be a separate, much larger decision.
