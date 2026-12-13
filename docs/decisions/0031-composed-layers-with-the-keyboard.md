# 0031. While the keyboard comes or goes, Qt's layers go through the compositor, too

Status: accepted (2026-12-13)

## Context

Decision 0029 describes a state in which an iPhone with a 120 Hz display shows about 80 of Qt's
pictures a second: the layer is shown without the compositor, and each picture takes one refresh
longer to appear. After an activation this always happened.

In an app whose page goes back while a text field below gets the focus again, and so the keyboard,
it happened in about every second motion, and lasted until the page was at rest. The recordings
show the same state: in all 39 slow motions of the first series a picture took 24 to 25 ms from its
hand-over to the display, and in none of the 254 others, where it was 16 to 17. The display itself
stayed at 120 Hz. Flings, page changes without the keyboard and slow drags had none of it.

Slow motions were more frequent after a gap of three or more refreshes at their start (26 of 53)
than without one (13 of 240). What makes iOS choose the state is not known.

A page that goes back with the keyboard in an app made with Flutter has a gap of six refreshes at
its start and 120 pictures a second after it, in 8 of 8 motions. Flutter is never shown without
the compositor. The gallery here has the same gap.

Options, measured on an iPhone, slow motions with the keyboard:

| Qt's layer | In that app | In the gallery |
|---|---|---|
| as in decision 0029 | 29 of 54 | 20 of 42 |
| not opaque for 1.1 s from the keyboard's start | 0 of 27 | 0 of 42 |
| not opaque for 2.4 s from the keyboard's start | 0 of 9 | |
| never opaque | 0 of 19 | |

Less work in the app's first picture was tried as well and did not remove the state.

## Decision

The layers are not opaque for 1.1 s from each time the keyboard begins to come or to go, as part of
`setHighRefreshRateEnabled(true)`, on iOS displays faster than 60 Hz.

- The time counts from the system's notification, which comes before anything moves. Keyboard and
  page are at rest after about 0.6 s.
- 1.1 s and not 2.4 s: every picture in that time appears one refresh later.
- Where it meets the time after an activation, the later of the two ends counts.

## Consequences

- For 1.1 s after the keyboard begins to move, a picture appears one refresh later than it could.
- The gap at the start of such a motion stays.
- The layer changes while the first pictures of the motion are shown, about 0.05 s into it. No
  motion turned slow after it.
- A list that still rolls when the 1.1 s end goes on at 120 pictures a second, in 13 of 13 flings,
  as without the change. In the first 250 ms after it one picture more than usual was missing in 4
  of the 13, without the change in 1 of 13. The slow state did not occur in that measurement,
  without the change either.
- Measured on one iPhone 15 Pro Max with iOS 27.2.1. iOS's notification of the keyboard was
  recorded with every motion in the gallery and with the 27 in the app; for the app's 54 it is
  inferred from how long they took.
