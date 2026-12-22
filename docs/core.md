# Core (`NativeExtras.Core`)

What the other modules share, and three things an app can use directly: the frame log, the
request for the display's high refresh rate and the interactive render thread.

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
