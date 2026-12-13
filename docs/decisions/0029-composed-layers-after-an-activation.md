# 0029. After an activation, Qt's layers go through the compositor

Status: accepted (2026-12-13)

## Context

With the high refresh rate on (decision 0014), whatever moved in the first half second after
an app became active ran at about 80 pictures a second on an iPhone with a 120 Hz display,
and at 120 from then on. The same list in an app made with Flutter had 120 from the start.

Recordings of the display show why. Right after the activation iOS puts Qt's Metal layer on
the display directly, without its compositor. For about half a second each picture then
takes one refresh longer to appear, the layer's three drawables come back later, and Qt waits
for them. Flutter's engine is never shown directly: it hands its pictures to a plain layer as
surfaces of its own.

Pictures a second on the display after an activation, five activations each (four without a
change):

| Qt's layer | 0 to 250 ms | 250 to 500 ms | Shown directly |
|---|---|---|---|
| as Qt makes it | 80.8 | 78.9 | yes |
| not opaque | 120.0 | 119.1 | no |
| its view 99 % opaque | 120.0 | 120.0 | no |
| rounded corners, as a control | 80.7 | 80.0 | yes |

Options:

1. Ask the display links for 120 Hz and nothing below. Tried: the same 80 in 8 of 8
   activations, so the rate that is asked for is not the cause.
2. A small view over Qt's, so that iOS has something to compose. Tried: iOS shows the layer
   directly all the same.
3. Never opaque, through windows with an alpha channel. Public API of Qt, set once. But a
   composed picture appears one refresh later for as long as the app runs: 25.5 ms instead
   of 17.3 from asking for the drawable.
4. Not opaque for a short time after each activation.
5. Present the pictures as Flutter does. Qt's view decides the class of its layer, so this
   needs a changed Qt.

## Decision

Option 4, as part of `setHighRefreshRateEnabled(true)`, on iOS displays faster than 60 Hz. An
app that asks for the display's rate means its first pictures as well.

- The layers are not opaque from the launch, and from the moment the app is no longer active,
  until 2.4 s after it became active. At the launch the time counts from the first window if
  that comes later.
- The end is a fixed time and does not wait for things to come to rest. Made opaque again in
  the middle of a fling 2.4 s after the activation, the layer showed 117.5 and 120.0 pictures a
  second in the two quarters of a second after it, with no gap above 16.7 ms; at rest, 117 to
  120 in the next fling.
- 2.4 s and not 1 s: that gives the same start, but made opaque again so early the layer
  shows only 97 to 100 pictures a second in the half second after it, in five of five
  activations. Times in between were not tried.
- Qt makes the layer opaque whenever it sets up its swap chain: for the first frame, for the
  first one of a return and for a new size. It does so on its render thread, right before
  `QQuickWindow::beforeFrameBegin`, which is where it is taken back.
- The rule is a class without iOS in it, tested on the desktop.

## Consequences

- Measured on the iPhone as built here, one launch and four returns: 113 to 120 pictures a
  second in the first half second, and none of 1548 pictures shown directly before the 2.4 s
  were over. After that the layer is shown directly again, with 113 to 120 pictures in the
  next half second and one gap of 20.8 ms, otherwise none above 16.7.
- For 2.4 s after each activation a picture appears one refresh later than it could. This
  includes short interruptions, such as a look at the Control Center.
- A window has to paint all of itself, as it does with an opaque `color`; otherwise what lies
  behind Qt's view shows through for that time. A window with an alpha channel is left alone.
- Measured with injected flings on one iPhone with iOS 27.2.1. The cost in power was not
  measured.
- Apple does not document when iOS shows a layer directly. The measurement has to be repeated
  with new versions of iOS and Qt.
