# 0018. System back on Android: the back key by default, the system's callbacks on request

Status: accepted (2026-11-28)

## Context

On Android the user goes back with a system gesture, button or key. Before this decision
a back closed the app whatever the `PageNavigator` showed.

Qt 6.11 delivers a back as the key `Qt::Key_Back` and closes the window if nothing accepts
it. It does not support the system's back callbacks (`OnBackInvokedCallback`, Android 13;
with the gesture's progress, Android 14), which are what the predictive back preview
needs: its manifest template turns them off. They can be turned on only in the app's
manifest, and listening to them takes Java code in the app's package. The modules are
static libraries, and Qt has no way for a static library to bring Java code into an app.

Android has its own page transition for this gesture. The navigator has only the iOS
transition so far; the Android one is a later step of the roadmap.

## Decision

- `NativeExtras.Navigation` owns the system's back. Every `PageNavigator` takes part
  without new API: a back goes to the navigator that is visible, enabled and has a page
  to pop. With none, the system keeps the back and leaves the app.
- By default the back comes as Qt's key, and it is taken last, after the focus item and
  its parents.
- An app that wants the preview enables the callbacks in its own manifest and calls
  `nativeextras_add_android_classes(<target>)`, which copies the modules' Java classes
  (a jar built with CMake) into the `libs` directory of the app's Android build, from
  where the Gradle project Qt generates takes every jar. The callback is registered only
  while a page can be popped, so that on a first page the system shows its own preview of
  leaving the app.
- Until the Android transition is ported, the system's progress drives the existing back
  swipe linearly: the top page follows the gesture to the right. The system decides
  whether the gesture goes through, not the navigator's velocity rule.

## Consequences

- An app gets a working back without doing anything, and the preview for one manifest
  attribute and one CMake call, in the way iOS features ask for `Info.plist` keys.
- The preview looks like the iOS transition for now. It is an interim state, to be
  replaced with the Android transition.
- Copying jars into `libs` relies on how Qt's deployment tool and Gradle template treat
  that directory. It is observed with Qt 6.11, not documented, and has to be checked again
  with new Qt versions. If Qt gains a mechanism for static libraries, or supports the
  callbacks itself, this is revisited.
- With the callbacks on, Android 16 still passes a back key or button on to Qt after it
  called the callback. The navigator ignores that key then; a focused popup still sees
  it, so such a back can close a popup and pop a page. A gesture never reaches a popup.
- Whether the app enabled the callbacks is read from the app's compiled manifest, because
  the system has no API to ask and warns in the log on every registration otherwise.
- `Qt::Key_Back` pops a page on every platform, also from a keyboard with such a key.
- Verified in an emulator with Android 16 only.
- Later (2026-12-01): the Android transition is ported. `PageNavigator.pageTransition`
  chooses it by default on Android, and the system's progress then drives Flutter's
  predictive back transition instead of the stand-in above (the page shrinks and moves
  aside; [flutter-reference.md](../flutter-reference.md), section 10). The stand-in
  remains what the preview does when an app chooses the slide transition on Android.
