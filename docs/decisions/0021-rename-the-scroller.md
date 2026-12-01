# 0021. The scroller is called `PlatformScroller`

Status: accepted (2026-12-01)

## Context

The type that scrolls a `Flickable` was called `BouncingScroller`, after the only thing it
did: the iOS bounce. Since the Android scroll physics were ported it also stops hard at
the edges and stretches the content, and that is its default on Android. The name said
the opposite of what the type does there. Type names describe what the type does
(CONTRIBUTING.md).

Its page counterpart, `PageNavigator`, has a name that fits both platforms and stays
([decision 0020](0020-page-transition-per-platform.md)).

## Decision

- The type is `PlatformScroller`, in `platformscroller.h` and `platformscroller.cpp`. The
  name says what its default does: it scrolls the way the platform it runs on scrolls.
- Nothing else changes: the property `physics` and its values `Platform`, `Bouncing` and
  `Clamping` keep their names, and so does the module, `NativeExtras.Physics`.
- The old name is not kept as an alias. The APIs are not stable yet and nothing is
  packaged, so there is no released code to keep working.

## Consequences

- An app that uses the old name has to rename it; the build or the QML engine reports
  each place.
- The name promises the platform's behavior. On a platform without a port of its own
  (the desktop today) the default is the iOS behavior, which the documentation states.
- Earlier commit messages and decision records keep the old name; they describe the state
  at their time.
