# 0020. The page transition follows the platform, and either one can be chosen

Status: accepted (2026-12-01)

## Context

`PageNavigator` moved its pages in one way, the iOS transition with its back swipe, a port
of Flutter's `CupertinoPageRoute`. On Android that is foreign: Android has its own page
transition and its own back gesture with a preview, and the preview drove the iOS back
swipe as a stand-in ([decision 0018](0018-android-system-back.md)).

Flutter has the Android behavior too. In the version the ports follow (3.41.7) a
`MaterialPageRoute` on Android uses `PredictiveBackPageTransitionsBuilder`: the
"fade forwards" transition for a push and a pop, and the predictive back transition
while the system's back gesture runs. It has no back swipe of its own there.

Options for how an app gets it:

1. **A second type**, one navigator per transition. An app that runs on both platforms
   would have to choose the type itself, and everything that takes a `PageNavigator`
   (the shell's tabs) would need a common base.
2. **One property on `PageNavigator`** that selects the transition, with a default that
   follows the platform.
3. **The platform's transition, fixed.** Simple, but the other transition could not be
   tried on a device, tests could not run both on one machine, and an app with its own
   look on both platforms could not keep it.

## Decision

- Option 2. `PageNavigator.pageTransition` is `PlatformTransition` (the default),
  `SlideTransition` or `FadeTransition`. `PlatformTransition` means `FadeTransition` on
  Android and `SlideTransition` everywhere else, so iOS and the desktop are unchanged.
- The names say what the transition does, not where it comes from (the naming rule in
  `CONTRIBUTING.md`): the pages slide over each other, or fade in over a short slide.
- `FadeTransition` is a port of what Flutter draws, verified against the Python reference
  like the iOS port ([decision 0003](0003-port-from-flutter-and-verify.md);
  [flutter-reference.md](../flutter-reference.md), section 17). It follows Flutter also
  where Flutter is only close to Android or has quirks: 450 ms instead of Android's
  spring, the finger's height taken in physical pixels, and the height offset that jumps
  back when a gesture is canceled. They are listed in the reference.
- With `FadeTransition` there is no back swipe from the edge strip, as in Flutter. The
  system's back gesture with a preview drives the predictive back transition, and the
  system decides whether the back goes through. A gesture that begins during a
  transition has no preview.
- A change of the property during a back gesture applies when the gesture and its
  animation end.

## Consequences

- An Android app gets Android's transition and preview without doing anything. An app
  that had the iOS transition on Android before gets a different one now, and asks for
  the old one with `SlideTransition`.
- Both transitions run on every platform, so the comparison tests cover both on the
  desktop and on a device, and the gallery can switch between them.
- A fading or rounded page is drawn into a texture first (a layer with a mask from
  `QtQuick.Effects`), because Qt Quick's opacity and clip cannot do either on a page as a
  whole. The navigation module's QML imports `QtQuick.Effects` for it.
