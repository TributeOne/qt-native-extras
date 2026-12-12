# 0027. The high refresh rate includes the rate of touches

Status: accepted (2026-12-12)

## Context

With the high refresh rate on (decision 0014), flings ran at about 120 pictures a second on
an iPhone, but lists dragged by a finger only at 60 to 80. Content under a finger moves when
a touch arrives. iOS delivers touches at 60 Hz unless a display link runs at the higher
rate, and Qt 6.11 pauses its link whenever no window has asked for a further frame, which
during a drag is after every one. Flutter's engine runs a display link of its own while a
finger is down, with an empty callback, for this reason.

Tests with injected touches do not show the problem: such touches do not come from iOS.

Options:

1. Keep an animation running while a finger is down, so that Qt's link does not pause. No
   native code, but every refresh renders the scene, also while the finger rests.
2. An empty display link while a finger is down, as Flutter does.
3. A switch of its own for apps.

## Decision

Option 2, as part of `setHighRefreshRateEnabled(true)`. An app that asks for the display's
rate means its drags as well; a second switch would only be one more thing to forget. It
applies to every window and every control, not only to `PlatformScroller`. It stays off on
displays of 60 Hz.

## Consequences

- Measured on an iPhone with a 120 Hz display, 50 drags by hand with 1450 moves: 99 % of the
  moves came 8.3 ms after the one before, which is 120 a second.
- While a finger is down the display runs at its high rate even if nothing moves. This costs
  some battery; Flutter pays the same.
- The frame log leaves this link out of the links it reads.
- It depends on how iOS ties touches to display links, which Apple does not document. If a
  later Qt keeps its link running during touches, the link here is not needed any more.
