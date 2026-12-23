# 0026. The keyboard is an inset the app pads with; Qt's window scroll can be turned off

Status: accepted (2026-12-12); amended by
[0047](0047-hosted-content-in-a-glass-box.md) (for which window the inset counts)

## Context

On iOS, Qt 6.11 keeps the text cursor above the software keyboard by moving the whole
window up (`QIOSInputContext::scrollToCursor`). While the window is moved, Qt raises it
above the status bar. Pages jump under the status bar and a black gap shows below them.
Qt has no switch for it: no environment variable, `Info.plist` key, window flag or input
method hint. QML gets `Qt.inputMethod.keyboardRectangle` at the start and end of the
keyboard's animation, but not the frames in between, the duration or the curve.

Flutter does it differently. Pages never move. The engine reports the keyboard as a bottom
inset of the view (`MediaQuery.viewInsets.bottom`) and animates it frame by frame along
with the keyboard. Content that should stay above the keyboard pads itself with that
inset. On iOS the engine animates a hidden view inside the keyboard notification, so UIKit
gives that animation the keyboard's own curve. If the animation is a spring, the engine
evaluates the spring per frame; otherwise it reads the view's presentation layer
(`FlutterKeyboardInsetManager.mm`).

Options for Qt's window scroll:

1. Leave it, and let apps pad on top of it. Qt would still move the window whenever it
   sees the cursor below the keyboard, for example at the first frame, before the padding
   arrives.
2. Patch the layer Qt animates, or the window levels. That needs two native patches
   against Qt internals.
3. Take Qt's keyboard gesture recognizer (`QIOSKeyboardListener`) off the window. Qt moves
   the window only while that recognizer is attached (`scrollableRootView()`). Qt still
   receives the keyboard notifications.
4. Ask Qt for a switch (a bug report). That is right in the long run, but does not help
   now.

## Decision

- `NativeExtras.Shell` has a singleton `Keyboard` with these properties:
  - `inset`: the part of the window the keyboard covers, animated frame by frame on iOS;
  - `targetInset`;
  - `visible`;
  - `animationDuration`;
  - `followsCursor`.
- The inset is a port of the Flutter engine's iOS keyboard handling
  (`keyboardinset.cpp`, reference `tools/keyboard_ref.py`). Elsewhere it follows
  `QInputMethod::keyboardRectangle` without animation, until a platform gets its own
  backend (Android: window insets with an animation callback).
- `followsCursor` defaults to `true`, Qt's behavior, so an app that does not know about
  the property keeps what it had. Set to `false`, it uses option 3: the backend takes the
  recognizer off after every focus window change. The recognizer is found by its class
  name.
- An app that pads its content with `Keyboard.inset` sets `followsCursor` to `false`.

## Consequences

- With `followsCursor: false`, Qt's gesture that hides the keyboard by dragging into it is
  gone. Flutter has no such gesture either.
- The hook depends on a class name and a behavior of Qt's iOS plugin. If a later Qt moves
  the window anyway, the backend logs a warning once. A Qt that offers a switch makes the
  hook unnecessary; the property can then use that switch instead.
- Switched off while Qt has the window moved, the property takes effect once the keyboard
  has hidden. Otherwise Qt could not move the window back.
- The inset is evaluated one display period ahead of the frame clock's tick, for the
  frame the tick prepares. Whether it moves in step with the keyboard is judged by eye on a
  device (`tests/manual/keyboard.md`).
- The gallery's keyboard scenario (`tests/scenarios/KeyboardScenario.qml`) checks on an
  iPhone that the window does not move with `followsCursor: false`, that the inset ends at
  the keyboard's height, and that Qt does move the window with `followsCursor: true`, so a
  Qt that breaks the hook fails the scenario.
- The iOS adjustment for Slide Over on iPad is not ported. In that mode the inset can be
  off.
