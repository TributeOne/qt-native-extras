# 0025. The system's volume is set through the system's volume view

Status: accepted (2026-12-04)

## Context

An app that is controlled from another device of the same user has to follow a volume set
there: the phone's own output volume should change, and the hardware buttons should move
the same value. The app's own gain does not give that, because the two levels multiply.

iOS has no interface for setting the system's volume. It offers `MPVolumeView`, a view
with a slider for the user. Apps that need to set the volume move that slider from code,
with the view in the window but out of sight. Apple does not document this, and it has
changed between iOS versions.

The options were to leave it to each app, or to hold the one known way in one place.

## Decision

- `SystemVolume::set()` in the Media module does it that way, on iOS only. It is a class
  of its own, apart from `AudioSession`, so that the documented and the undocumented parts
  do not mix.
- Its header and `docs/media.md` say plainly that this is not a documented interface and
  can stop working with any iOS version.
- The call does not claim success: it answers whether there was a slider to move, and the
  app reads the outcome from `AudioSession::outputVolumeChanged()`.

## Consequences

- The module keeps a view of the system in the app's window from the first call on. While
  it is there the system does not show its volume overlay.
- A new iOS version can break this without a build error. It has to be tried on a device
  after each one.
- An app that never calls it gets no view. The frameworks it needs (MediaPlayer, UIKit)
  are the ones the module links for `MediaSession` anyway.
