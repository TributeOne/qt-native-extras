# Core (`NativeExtras.Core`)

What the other modules share, and five things an app can use directly: the frame log, the
request for the display's high refresh rate, the interactive render thread, VoiceOver's
scroll gesture and the rows of an item view for assistive technology.

- `FrameClock` (C++, `frameclock.h`): one tick per rendered frame with a sub-millisecond
  frame time. On iOS with the high refresh rate enabled it is the target time of Qt's display
  link, when the frame is shown, so a tick delayed by other work does not move an animation
  further; elsewhere it follows the wall clock
  ([0045](decisions/0045-frame-time-from-the-display-link.md)). The scroll physics and the page
  transitions animate on it. Apps do not need it.
- `FrameLog` (QML singleton): the frame rate of the frames that were actually rendered.
- `NativeExtras::setHighRefreshRateEnabled()` (C++, `refreshrate.h`): 120 Hz on ProMotion
  devices.
- `NativeExtras::setInteractiveRenderThreadEnabled()` (C++, `renderthread.h`): Qt Quick's
  render thread in the main thread's scheduling class on iOS and macOS.
- `NativeExtras::setAccessibleScrollEnabled()` (C++, `accessiblescroll.h`): VoiceOver's
  swipe with three fingers scrolls the `Flickable` around the element it is made on, on
  iOS.
- `NativeExtras::setAccessibleRowsEnabled()` (C++, `accessiblerows.h`): the rows of a
  `ListView` or a `GridView` stay known to assistive technology after the view has moved,
  on every platform.

## High refresh rate

Qt 6.11 renders at 60 Hz on iPhones and iPads with a 120 Hz display: it drives its windows
from a `CADisplayLink` without a frame rate range, and iOS gives such a link 60 Hz. An app
that wants 120 Hz says so, once, at the start of `main()`:

```cpp
#include "refreshrate.h"

int main(int argc, char *argv[])
{
    NativeExtras::setHighRefreshRateEnabled(true);
    QGuiApplication app(argc, argv);
    ...
}
```

On iPhone the app's `Info.plist` also needs this key; without it iOS caps every display
link at 60 Hz (iPad does not need it):

```xml
<key>CADisableMinimumFrameDurationOnPhone</key>
<true/>
```

Both are needed. Measured on an iPhone: the key alone 55 fps, the request alone 57, both
120. See `examples/gallery/main.cpp` and `examples/gallery/ios/Info.plist.in`.

Rules:

- **Off by default.** Linking a module does not change the frame rate or anything else
  about the system's classes.
- **Call it before the `QGuiApplication` is constructed**, from the main thread. Qt
  creates its display link while the application object is constructed, and the request
  reaches a link only at the moment it is added to a run loop. A later call prints a
  warning and does not change Qt's frame rate. A missing `Info.plist` key on iPhone also
  prints a warning.
- **It is a choice made at start, not a switch.** `setHighRefreshRateEnabled(false)` stops
  the requests for display links created afterwards. A link that was asked keeps its
  range, and Qt's link lives as long as the app, so the frame rate does not go back to
  60 Hz at run time.
- **Other platforms**: Qt renders at the display's rate there. The function does nothing
  and `isHighRefreshRateEnabled()` returns `false`.

How it works on iOS: Qt gives no access to its display link. With the first
`setHighRefreshRateEnabled(true)`, `-[CADisplayLink addToRunLoop:forMode:]` is replaced by
a method that asks for 80 to 120 Hz and then calls the original. This applies to every
display link of the process that is added while the setting is on, UIKit's own included
(UIKit sets the range of its links itself afterwards). The replacement stays installed for
the life of the process; turned off, it only passes the call on. The reasons are in
[decision 0014](decisions/0014-high-refresh-rate-is-opt-in.md).

**Touches.** iOS delivers a finger's moves at 60 Hz, also on a 120 Hz display, unless a
display link runs at the higher rate. Qt pauses its link after every frame that asked for no
further one, and content that follows a finger asks for one frame per move. So without more
a drag stays at 60 pictures a second, while the fling after it runs at 120. While the
setting is on, an empty display link runs from the first touch down to the last lift, on
displays faster than 60 Hz only, as Flutter's engine does. It draws nothing. See
[decision 0027](decisions/0027-touch-rate-with-the-refresh-rate.md).

**After an activation.** Right after an app became active, iOS shows Qt's layer directly on
the display, and for about half a second only 80 of 120 pictures a second arrive. While the
setting is on, the layers Qt Quick draws into are therefore not opaque from the launch and
from every return until 2.4 s after the activation, on displays faster than 60 Hz only. In
that time each picture appears one refresh later, about 8 ms. Nothing changes in how a window
looks as long as it paints all of itself, as it does with an opaque `color`. A window with an
alpha channel is left as it is. See
[decision 0029](decisions/0029-composed-layers-after-an-activation.md).

**With the keyboard.** The same can happen when the keyboard comes or goes while a page moves.
The layers are therefore not opaque for 1.1 s from each such moment either, at the same price.
See [decision 0031](decisions/0031-composed-layers-with-the-keyboard.md).

## Interactive render thread

Qt Quick's threaded render loop, the one it uses on iOS and macOS, starts each window's render
thread without a quality-of-service class. The thread then runs in the default class, while
the main thread that prepares its frames runs as user-interactive. Under load the render
thread is the one that waits. An app that wants it in the main thread's class says so, once,
in `main()`, beside the high refresh rate:

```cpp
#include "refreshrate.h"
#include "renderthread.h"

int main(int argc, char *argv[])
{
    NativeExtras::setHighRefreshRateEnabled(true);
    NativeExtras::setInteractiveRenderThreadEnabled(true);
    QGuiApplication app(argc, argv);
    ...
}
```

Measured on an iPhone at 120 Hz, 12 alternating runs of 275 s of list movement per setting,
without and with: refreshes lost 6 and 0, frames rendered for longer than 1.5 refreshes 6
and 0, late ticks 12 and 5, hitches at speed 18 and 5.

Rules:

- **Off by default.** Linking a module changes no thread's class.
- **Before or after the `QGuiApplication`**, from the main thread. Called first it waits for
  the application object.
- **Every window, every render thread.** Each `QQuickWindow` with a platform surface, also
  one made later, raises its render thread at that thread's first frame with Qt's own
  `QThread::setServiceLevel(QThread::QualityOfService::High)`, which Qt maps to
  `QOS_CLASS_USER_INTERACTIVE`. A render thread that Qt makes anew, after a window was hidden
  and shown, is raised again.
- **Not the main thread.** Under the basic render loop, which renders on the main thread,
  nothing changes.
- **Never lower, never above the main thread.** User-interactive is the highest class and the
  main thread's own.
- **A choice made at start.** Disabling stops the raising from then on; a raised thread keeps
  its class until it ends.
- **Other platforms**: the function does nothing and
  `isInteractiveRenderThreadEnabled()` returns `false`. (Qt's call does nothing on Linux and
  Android; on Windows it turns off the power throttling of the thread, which the toolkit
  leaves alone.)

On macOS the class was read back on a render thread in a test (21, the default, without; 33,
user-interactive, with); whether frames gain from it there was not measured. See
[decision 0046](decisions/0046-interactive-render-thread.md).

## VoiceOver's scroll gesture

VoiceOver scrolls with a swipe of three fingers. Qt's iOS plugin hands that to the element
under VoiceOver's cursor alone and answers that it scrolled: in a list of a Qt Quick app
nothing moves and VoiceOver says nothing. An app that wants the gesture to work says so,
once, after the application object exists:

```cpp
#include "accessiblescroll.h"

QGuiApplication app(argc, argv);
NativeExtras::setAccessibleScrollEnabled(true);
```

From then on the nearest `Flickable` around the element that can still move that way (a
`ListView`, a `GridView`, a plain `Flickable`; in the app's window and in a `GlassBox` or a
`Sheet`) moves by a page, VoiceOver is told the new place and its cursor goes to the
topmost element shown whole on the new page. At an end the answer is no and VoiceOver
makes its sound. A list needs nothing for it: no accessible action, no handler, no scroller
of this project.

- The page is what shows of the `Flickable`: its rectangle less its `topMargin` and
  `bottomMargin` (give a list under a bar of the app a margin as high as the bar; where a
  margin is plain padding the page is that much shorter), and between the native bars of an
  `AppShell`. In content with rows the row cut off at the edge begins or ends the page, and
  a row taller than the page is paged through; other content moves by nine tenths of what
  shows. A row is what a `ListView` or a `GridView` shows for an index, and in a plain
  `Flickable` an item of the content with a whole-numbered `index` (a `Repeater`'s item).
  The move is written at once; where an app's `Behavior` animates `contentY`, VoiceOver is
  told when the content has come to rest.
- The place is told as "Rows 9 to 16 of 400" (a view with a `count` and rows shown whole),
  "Page 2 of 5" or "40 percent": the first of them that differs from what VoiceOver was
  told last, because it takes the same words twice for an end. To translate them, the
  context is `NativeExtras::AccessibleScroll` (it was `NativeExtras::AppShell` while only
  the shell paged).
- An app's own handler wins where it is nearer: `Accessible.onScrollDownAction`,
  `onScrollUpAction`, `onNextPageAction`, `onPreviousPageAction` on the element or on an
  item around it, before a `Flickable` that can move, is run instead, and the answer is
  yes. Sideways (`onScrollLeftAction`, `onScrollRightAction`) only such a handler answers;
  without one the answer is no.
- A `Flickable` that is not `interactive` is scrolled too (a `PlatformScroller` or the app
  moves it); a disabled one is not. No other `Flickable` can be left out.
- The rows of the list that was moved are put right for assistive technology on the way
  (the next section): VoiceOver's cursor needs the row it goes to. An app with lists
  turns both switches on.
- An `AppShell` with native bars turns the gesture on while its bars are shown, whatever
  the switch says.
- It replaces one method of a class of Qt's iOS plugin, found by name, which is no public
  API of Qt, and only where that class has the method itself in the shape Qt 6.11 has.
  Where a Qt differs a warning says so once and VoiceOver works as Qt alone provides. With
  the switch off Qt's own method runs
  ([decision 0049](decisions/0049-voiceover-scroll-reaches-the-flickable.md)).
- Other platforms: the call does nothing.

Status: the rule is covered by an automated test (`tests/auto/accessiblescrolltest.cpp`),
the guards on Qt's plugin by another (`tests/auto/accessibleplugintest.mm`). On an iPhone
15 Pro Max with iOS 27.2 the gesture was sent to elements from inside a test build of an
app: a list of 12 rows on a page (to the end in one page, no at the end, back, no at the
beginning, the rows of each page among the elements afterwards), a list of 45 rows (three
pages, each beginning with the row that was cut off), and earlier a table in a sheet and
a picker in a glass box; with the switch off Qt's own answer came back (yes, nothing
moved). Not run: VoiceOver itself with three fingers, what it speaks, its sound at an
end and where its cursor goes (`tests/manual/shell.md`); an app's own handler and a
`Behavior` on `contentY` on a device (both in the automated test).

## An item view's rows for assistive technology

A `ListView` and a `GridView` of Qt Quick decide in their layout pass which delegates
assistive technology is told of, the ones in the viewport, and not again when they are
scrolled (Qt 6.11). A row that was outside the viewport at the last layout pass stays
unknown to a screen reader when it is scrolled into view, a row that leaves stays known,
and a view with `reuseItems` loses its rows altogether after a page or two. A layout pass
runs when the model or the view's size changes, so a list that is only scrolled does not
recover. On every platform, and for anything that reads the accessible tree, a UI test
too. An app that wants its rows kept right says so, once, after the application object
exists:

```cpp
#include "accessiblerows.h"

QGuiApplication app(argc, argv);
NativeExtras::setAccessibleRowsEnabled(true);
```

From then on, while assistive technology is in use, every `ListView` and `GridView` shown in
a window of the app (a `GlassBox`'s and a `Sheet`'s too) is looked at a tenth of a second
after the window has drawn, and each row the view shows is told or not by Qt's own rule: it
lies in the viewport (the display margins counted, an edge that touches counted too). A
delegate needs no `index` property for it. Whatever moved the view: a finger, a fling, a
`PlatformScroller`, a written `contentY`, a model change, VoiceOver's scroll.

- What is written is `Accessible.ignored` of the delegate's root item, and only where the
  root has Accessible properties (written in QML, or a control of Qt Quick Controls). A
  root without them, a bare `Text` for one, is left as Qt leaves it: give it an
  `Accessible.role` or `Accessible.name`.
- `Accessible.ignored` set by the app on a delegate's root does not hold: the viewport
  decides, here after every frame, under Qt alone at every layout pass. A binding stays in
  place and writes again when it is evaluated again. To leave a row out, or to tell it
  through a stand-in, keep Accessible properties off the root and put the element one
  level below it: that is never touched, by Qt or by this.
- The header, the footer, the highlight and sections are not touched. `TableView` and
  `PathView` are not looked at. Qt Quick content in a `QQuickWidget` or under a
  `QQuickRenderControl` is not covered: the frames of a `QQuickWindow` are what is
  followed.
- At the viewport's very edge two things differ from Qt's own pass: a `ListView` row
  under a section header counts from the row, not from its header, and a delegate without
  a size is no row. A `GridView` counts the cell, as Qt does.
- It needs a Qt built with accessibility (`QT_CONFIG(accessibility)`), which every
  platform's default build is.
- Rows outside the viewport are not told, as Qt means it: VoiceOver's swipe to the next
  element ends at the last row that touches the viewport, and the rows beyond are reached
  after a scroll (VoiceOver's scroll gesture above; an `AppShell` with native bars also
  scrolls a focused row into view).
- Nothing runs while no assistive technology is in use: no event filter, no connection,
  no timer.
- Each row that changes makes Qt tell the platform that an element came or went, as it
  does for an `Accessible.ignored` the app writes. On iOS the view of every window whose
  rows changed is then asked to forget the elements it has built: Qt's plugin does that
  by itself for top-level windows only, not for the window of a native container (as
  [Dialogs](dialogs.md) does for its own).
- It leans on Qt Quick's class names for an item view and for the attached Accessible
  object, read from meta objects, on the views' public properties, and on their methods
  `indexAt()` and `itemAtIndex()` answering for the rows a view keeps ready outside its
  viewport, which they do in Qt 6.11 and the documentation does not promise. When
  Qt writes the flag wherever it culls a delegate, this gets a version gate and goes
  ([decision 0050](decisions/0050-an-item-views-rows-for-assistive-technology.md)).

Status: an automated test shows Qt's fault and the repair
(`tests/auto/accessiblerowstest.cpp`; its first four functions fail when Qt mends it). On
an iPhone 15 Pro Max with iOS 27.2, in a test build of an app, the elements Qt gives UIKit
were read against the rows' places, in a list of 12 rows and one of 45: after a written
`contentY`, a finger's drag and VoiceOver's scroll, off and on. Off, the rows that came
into view were missing each time; on, the rows told were the rows in view, at their
places. Not run: VoiceOver itself, a fling, a list in a `GlassBox` or a `Sheet`, Android,
a desktop's screen reader.

## FrameLog

A Qt Quick app renders nothing while idle, so frames per second over a fixed time say
little. `FrameLog` measures per episode: a run of frames without a gap of more than
50 ms.

```qml
import NativeExtras.Core

Window {
    id: window

    Component.onCompleted: FrameLog.window = window

    Text { text: FrameLog.fps + " fps" }
}
```

| Member | Meaning |
|---|---|
| `window` | the `QQuickWindow` to measure (one at a time) |
| `fps` | frame rate of the last episode, or of the running one (updated every 250 ms) |
| `logging` | log lines on or off. Starts on when the app is started with `--frame-log` or the environment variable `NATIVEEXTRAS_FRAME_LOG` is set. `fps` is measured either way |
| `navStart(what)` | starts timing a page change; call it where the request begins. The next push or pop of a `PageNavigator` logs a `nav:` line |

While `logging` is on, each episode of at least 3 frames logs two lines (the numbers are
an example):

```
frames: [route] push n=61 dur=499.8ms fps=120.0 median=8.33ms p95=8.41ms max=8.52ms slow(>12ms)=0 link=8.33ms
phases: [route] push sync=0.05/0.21/0.40 render=0.61/0.95/1.30 swap=0.04/0.10/0.22 begin=0.03/0.08/0.15 polish=0.12/0.30/0.71 mainLate=0.42/0.90/1.60
```

- The activities (`drag`, `fling`, `push`, `pop`, `backswipe`, `settle`, joined with `+`,
  or `other`) are what the modules were doing during the episode. `[route]` marks episodes
  with a page transition.
- `fps` is (n − 1) / dur. `slow` counts intervals above 12 ms.
- An episode longer than 2 s is logged in parts: `part=1`, `part=2`, …, the last one with
  `(end)`.
- `phases` gives median/p95/max in ms of each frame's steps in Qt's render loop; the
  comment in `src/core/framelog.h` defines them.
- `link=` and `mainLate=` exist on iOS only, and only when the high refresh rate was
  enabled, because that is what knows the display links: the period iOS granted Qt's
  display link, and how late the main thread got to the frame after its vsync.
- On iOS the first frame also logs the thermal state, Low Power Mode, the screen's maximum
  frame rate, the `Info.plist` key and the known display links (`FrameLog: …` lines).

A `nav:` line gives the time a page change took before its first moving frame, which the
episodes leave out:

```
nav: <what> request->call=..ms call->moved=..ms moved->swapped=..ms total=..ms
```
