# 0024. An app can lead the audio session, and ask for background time

Status: accepted (2026-12-04)

## Context

`MediaSession` leads the audio session on iOS: it sets the playback category when the
first session becomes active and activates at each change to `Playing`, on a queue of its
own and without a result ([decision 0013](0013-media-session-without-playback.md)). That
fits an app that plays with a ready-made player.

An app with an audio engine of its own needs more. The engine decides when the session
has to be active, and it must know the system's answer before it starts its output: an
activation can be refused (a call is going on), and an engine that starts anyway plays
into nothing. The same app needs time to finish what it plays after it left the
foreground, and the system's output volume. It asked for the three as plain C++, each
linked only where it is used.

The options for the audio session were a property on `MediaSession` (several sessions can
exist, the audio session exists once), a module of its own (it would have to reach into
Media to stop it from activating), or a class in Media beside `MediaSession`.

## Decision

- `AudioSession` is a class in the Media module, one object per process, C++ only. It sets
  the category, activates with the system's result (the error's code as the system gives
  it, and its text), answers whether other audio plays, reads the output volume and
  reports its changes and a reset of the media services.
- Who leads is a switch on it: `Control::Module` (the default, today's behavior) or
  `Control::App`. With `App`, `MediaSession` sets no category and never activates;
  everything else of it stays.
- Its calls are allowed from any thread and block their caller. The module does not move
  them to a thread: the app knows when a wait of tens of milliseconds hurts.
- There is no call to deactivate. No app asked for it.
- Background time is a module of its own, `NativeExtras.Background`, with one class,
  `BackgroundTask`. It needs UIKit only and nothing of Media.
- A task that expires is ended by the module after `expired()` was delivered, because the
  system ends an app whose task stays open.
- On platforms without these things the calls succeed and do nothing, so an app needs no
  platform checks.

## Consequences

- An app that leads has the duties the module had: the category before it activates, both
  again after `mediaServicesReset()`, and being active before the system shows it as now
  playing.
- The output volume on iOS is only kept up to date while the session is active.
  `outputVolume()` cannot tell a stale value from a fresh one, because the system does
  not.
- Neither part has a page in the gallery or a hand test here. They were built for an app
  that proves them on its devices; until then their status in the docs says "not run on a
  device".
- Setting the volume is a decision of its own ([0025](0025-system-volume-through-the-volume-view.md)).
