# 0046. Qt Quick's render thread in the main thread's scheduling class on iOS and macOS

Status: accepted (2026-12-22)

## Context

On iOS and macOS Qt Quick renders with its threaded render loop: Metal is not OpenGL, so
`QSGRenderLoop::instance()` picks `QSGThreadedRenderLoop` (qtdeclarative, tag v6.11.3,
`src/quick/scenegraph/qsgrenderloop.cpp`, lines 186-199), and each window gets a render thread
(`QSGRenderThread`, a `QThread`). Qt starts it without a quality-of-service class. Read on an
iPhone with `qos_class_self()`: 21 (`QOS_CLASS_DEFAULT`) on the render thread, 33
(`QOS_CLASS_USER_INTERACTIVE`) on the main thread. So the thread that puts every frame on the
display ranks below the one that prepares it, and under load it is the one that waits.

Measured on an iPhone at 120 Hz, 12 alternating runs per setting, each 275 s of list movement,
with the render thread left as Qt starts it and raised to 33:

| | as started | raised |
|---|---|---|
| refreshes lost | 6 | 0 |
| frames rendered for longer than 1.5 refreshes | 6 | 0 |
| late ticks | 12 | 5 |
| hitches at speed | 18 | 5 |

What Qt 6.11 offers: `QThread::setServiceLevel(QThread::QualityOfService)` (since 6.9),
callable on the thread itself or before it starts; per its documentation implemented on Apple
platforms and Windows, without effect elsewhere. In qtbase (tag v6.11.0):

- `QThread::setServiceLevel()` (`src/corelib/thread/qthread.cpp`) stores the level of a thread
  that is not running, or calls `QThreadPrivate::setQualityOfServiceLevel()` on the running one
  (asserting that it is the current thread).
- On Darwin that calls `pthread_set_qos_class_self_np()` with
  `QThreadPrivate::nativeQualityOfServiceClass()` (`src/corelib/thread/qthread_unix.cpp`, lines
  1067-1096): `High` is `QOS_CLASS_USER_INTERACTIVE`, `Eco` `QOS_CLASS_UTILITY`, `Auto`
  `QOS_CLASS_DEFAULT`. A thread started again with a level other than `Auto` gets it through
  its attributes (`pthread_attr_set_qos_class_np()`, line 792).
- On Windows (`qthread_win.cpp`) `High` turns off the thread's power throttling
  (`SetThreadInformation`, `ThreadPowerThrottling`). Elsewhere nothing happens.

Qt Quick gives no access to its render thread, but `QQuickWindow::beforeRendering()` is emitted
on it for every frame, and a direct connection runs there. `sceneGraphInitialized()` also runs
on it, once per scene graph, but a window whose scene graph exists already when an app turns
the setting on would never send it, and whether every new render thread comes with a new
scene graph is Qt's internal matter.

## Decision

- A switch of its own, `setInteractiveRenderThreadEnabled(bool)` in `src/core/renderthread.h`,
  beside the high refresh rate, off by default. Not part of `setHighRefreshRateEnabled()`: that
  one is iOS only and does nothing on macOS, it must come before the application object, and
  the render thread's class helps at 60 Hz too. Callable before the application object (it then
  waits for it with `qAddPreRoutine()`, as the refresh rate's touch and layer parts do) or after.
- The mechanism is Qt's own call, `QThread::currentThread()->setServiceLevel(High)`, made on the
  render thread itself. No private API. A test reads the class back with `qos_class_self()`: 21
  on a new thread, 33 after the call.
- The hook: a direct connection to `beforeRendering()` of every `QQuickWindow` with a platform
  surface, those there are when the setting comes on (`QGuiApplication::allWindows()`) and every
  one whose surface is created later (an event filter on the application for
  `QPlatformSurfaceEvent::SurfaceCreated`, as `ComposedLayers` finds its windows; Qt Quick
  renders only into a surface that exists, so this comes before the window's first frame). A
  window is connected once, also when its surface is made again. A window without a platform
  surface (rendered through `QQuickRenderControl`, on a thread of its owner's choosing) is left
  alone.
- Once per render thread: a `thread_local` flag, set at the thread's first frame. A render
  thread that Qt makes anew (a window hidden and shown, a scene graph invalidated and made
  again) starts without it and is raised again; the same `QThread` started again gets the level
  from Qt itself. Each later frame costs one look at the flag.
- Never the main thread: under the basic render loop `beforeRendering()` comes on the main
  thread (`QThread::isMainThread()`), and then nothing is done.
- Never lowered, never above the main thread: `High` is user-interactive, the highest class
  and the one the main thread of an iOS or macOS app runs in. The call is only ever made with
  `High`.
- Apple platforms only: `renderthread_apple.cpp` (iOS and macOS) makes the call,
  `renderthread_stub.cpp` makes none, picked by `src/core/CMakeLists.txt` (`if(APPLE)`). Qt's
  call alone would do nothing on Linux and Android, but on Windows it would change the power
  throttling, which is a different decision. Off Apple platforms the switch does nothing and
  `isInteractiveRenderThreadEnabled()` stays `false`.
- Disabling deletes the hook: render threads are no longer raised from then on, and a raised one
  keeps its class until it ends.
- The gallery turns it on beside the high refresh rate. The test host does not, so that its
  frame measurements stay comparable with earlier ones.

## Consequences

- iOS: the render thread runs in the main thread's class. The numbers above were measured with
  the class set on the render thread; the switch itself is to be confirmed on a device: the
  frame log of the same list movement, and `qos_class_self()` read on the render thread.
- macOS: the same call for the same reason, and the threaded render loop is Qt's choice there
  too. What was measured on macOS is the class itself: `tests/auto/renderthreadtest.cpp` (ctest
  `renderthread-threaded` and `renderthread-threaded-early`) renders a real window on a render
  thread (the offscreen platform with `QSG_RENDER_LOOP=threaded`, Qt Quick's software backend
  and its threaded loop, not Metal's) and reads 21 there without the switch and 33 with it,
  also after the window was hidden and shown. Whether frames on a Mac gain from it was not
  measured; it is applied, not proven.
- The rule itself is tested on threads of the test's own: once per thread, again on a new
  thread, never on the main thread, every window (made before or after the hook, with its
  surface made again, not without a surface, none once disabled).
- Other platforms: unchanged.
