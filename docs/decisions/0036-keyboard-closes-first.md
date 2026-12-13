# 0036. On iOS the keyboard closes before the focus leaves the field

Status: accepted (2026-12-13)

## Context

When the keyboard closed on an iPhone 15 Pro Max with iOS 27.2.1, the app showed no new picture for
10 refreshes of its 120 Hz display, a Flutter app for 4 to 5. Opening it took both about 6.

The time passes in Qt, on the main thread, as the focus leaves the text field. Qt commits the input
method and then resets it, and both tell UIKit that the text has changed, though it has not. UIKit
takes 36 and 25 ms for that. Only then does the keyboard begin to close, which takes 14 ms.

| Measured on that iPhone, medians | Pause, refreshes |
|---|---|
| The focus is taken, the keyboard follows | 10 |
| The keyboard is hidden, then the focus is taken | 5, with a page change 6 |
| The focus is taken, Qt's two messages left out (a trial) | 5, with a page change 6 |

Options:

1. Keep Qt's two messages from UIKit. It needs Qt's private classes and gains nothing over option 2.
2. Hide the keyboard first, with `QInputMethod::hide()`.

## Decision

Option 2, on iOS only.

- `PageNavigator` does it where it moves the focus itself: when a page comes or goes, and when a
  back swipe begins. Not if the page that comes has the focus in a text field, as the keyboard
  would go down and up again.
- `Keyboard.hide()` does it for the app: a tap beside the field, a Done button.
- As the keyboard closes, Qt takes the focus from the whole window. It is put back afterwards, so
  that a hardware keyboard still reaches the page.
- Text that is being composed is committed first. That costs the time of one message, and loses no
  text.

## Consequences

- An app that takes the focus from a field itself, with `focus = false`, still has the long pause:
  Qt's commit is the first thing that happens then, and nothing public comes before it. It should
  call `Keyboard.hide()`.
- `activeFocus` of the items around the field turns false and true again when the keyboard closes
  this way.
- Other systems keep the order they had.
