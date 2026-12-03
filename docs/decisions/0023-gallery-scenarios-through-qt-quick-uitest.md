# 0023. The gallery is driven through scenarios, with qt-quick-uitest

Status: accepted (2026-12-03)

## Context

The comparison tests check the ported behavior with numbers, in a host app made for them
([decision 0003](0003-port-from-flutter-and-verify.md)). Nothing checked the gallery
itself: that its pages open, scroll and go back, on every change, without a person tapping
through it. The hand tests in `tests/manual` do that before a release, on a device.

A harness for exactly this exists: `qt-quick-uitest` runs a real Qt Quick app under Qt
Quick Test through ordered scenarios and writes a step log and a picture per step. It is a
repo of its own under the BSD 3-Clause License, meant to be fetched by the apps that use
it. The options were to copy it, to write something of our own in `tests/auto`, or to
fetch it.

## Decision

- The gallery's scenarios run on `qt-quick-uitest`, fetched with CMake's `FetchContent`
  at a pinned commit. Nothing of it is copied into this repo. What the scenarios need and
  the harness lacks is added there, not worked around here.
- The scenarios live in `tests/scenarios`, a folder of their own: the import scan of the
  test host in `tests/auto` walks every folder below it and would take the scenarios'
  imports for the host's.
- The gallery's pages become a static library, `NativeExtrasGalleryQml`, that the gallery
  app and the scenario program both link. The scenario program creates the gallery's own
  `Main` window; there is no second copy of the pages.
- Scenarios find items by `objectName`. The gallery's pages and rows carry names for that
  and nothing else changes in them.
- Input is touch on every platform: a tap and a drag as a finger makes them, also on the
  Mac. The modules are made for touch; their mouse handling is a convenience of the
  desktop.
- A scenario shows that a page reacts (the list moved, the page went back). How it moves
  stays the business of the comparison tests.
- The build switch is `NATIVEEXTRAS_BUILD_SCENARIOS`, on by default where the harness was
  run (macOS and iOS) when this repo is built on its own. Configuring then needs the
  network once.

## Consequences

- `tools/run-scenarios.sh` builds and runs the scenarios on the Mac, offscreen by default,
  and `tools/run-scenarios-ios.sh` on an iPhone on a cable. Both use the harness's script
  libraries, so they fetch the harness before they configure anything.
- A QML warning during a run fails the step it came in. The first run found one in the
  Qt Quick bars (a button reading its action after the action's page was gone).
- The harness reaches Qt Quick items only. The native bars of the iOS backend are UIKit
  views: scenarios on an iPhone stay inside the Qt content, and the tabs and the bar's
  actions are covered on the Mac, with the Qt Quick backend.
- Moving to a newer harness is a change of the pinned commit in
  `tests/scenarios/QuickUiTestPin.cmake`, the one place that names it for the build and
  for the start scripts.
- An app's `objectName`s are now something a test depends on: renaming one means changing
  the scenario that uses it.
