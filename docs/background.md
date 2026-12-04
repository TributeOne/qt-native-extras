# Background time (`NativeExtras.Background`)

`BackgroundTask` asks the system for time to finish something after the app left the
foreground ([decision 0024](decisions/0024-app-led-audio-session-and-background-time.md)).

Backend: iOS, a background task of `UIApplication`. iOS suspends an app shortly after it
leaves the foreground; while a task is open the app runs on for a limited time, and the
system tells it before that time is over. On every other platform nothing suspends the app
in this way: a task is granted, the remaining time is infinite and it never expires.

Status: new. The iOS backend builds and links; it has not been run on a device from this
repo. What the class does by itself is covered by an automated test
(`tests/auto/backgroundtasktest.cpp`).

## Interface

```cpp
#include <backgroundtask.h>

NativeExtras::BackgroundTask task;
QObject::connect(&task, &NativeExtras::BackgroundTask::expired, [&] { engine.stop(); });

if (task.begin(QStringLiteral("fade out")))
    engine.fadeOut();
// later
task.end();
```

| Member | Meaning |
|---|---|
| `begin(name)` | Asks the system for time. False: the system gives none. While a task is open the call keeps it and answers true. `name` is optional and shows in the system's debugging tools. |
| `end()` | Gives the time back. Does nothing without an open task. Destroying the object ends its task, too. |
| `active` (`isActive()`) | Whether a task is open. |
| `remainingSeconds()` | What is left of the app's time in the background, in seconds; infinite while the app is in the foreground. |
| `expiryGrace` (`setExpiryGrace(ms)`) | How long the task stays open after `expired()`, in ms. 0 by default. |
| `expired()` | The time is over. The task is ended when the signal's receivers have returned, or after the grace. |

- Main thread only.
- On `expired()` the app stops right there what the task kept running. The module ends
  the task after the signal, because the system ends an app whose task stays open.
- An app whose receiver only hands the expiry to another thread, which then has to get a
  last message out, sets `expiryGrace`: the task stays open for that long after the
  signal, or until the app calls `end()`, whichever comes first. Apple does not say how
  long an app may keep a task open after the system asked for it; it calls the handler
  "shortly before" the time is over and ends an app that does not end its task. Keep the
  grace to what the app needs, a few seconds at the very most, and call `end()` as soon
  as the work is out.
- The remaining time is the app's, not the task's: every open task of the process counts
  against the same time, and the system decides how long it is.
- The type is also registered for QML (`import NativeExtras.Background`), with the same
  members.
- Framework on iOS: UIKit.
- The module stands alone. An app that does not link it gets none of it.
