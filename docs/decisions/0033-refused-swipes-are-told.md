# 0033. A page hears of a back swipe it refuses

Status: accepted (2026-12-13)

## Context

A page can refuse to be left with `PageNavigator.canPop: false`, while it saves or holds unsaved
input. A refused system back or back button reached it as `popRefused()`. A back swipe did not: it
never started, and the finger stayed with what lay under it. An app that wants to ask "Discard your
changes?" could do so for the button, but the swipe was silent.

Flutter does the same. `ModalRoute.popGestureEnabled` is false for such a page, and `PopScope`
hears nothing of the swipe (3.47.9, `widgets/routes.dart`).

## Decision

A swipe that would have moved the page sends `popRefused()` once, as the finger passes the touch
slop in the edge strip. The page does not move. The navigator takes the touch from there, as for a
swipe that moves a page, so a slider at the edge does not move under the question.

- A tap or a vertical drag in the strip is no swipe.
- In a navigator inside a page, the page that says no hears it and nobody else.
- The signal does not say that it came from a swipe. Nothing has needed it.

## Consequences

- This goes beyond Flutter on purpose.
- A page that refuses for another reason, while it saves for instance, gets the signal as well, and
  has to look at its own state.
- What lies in the strip of such a page no longer follows a horizontal drag that starts there.
