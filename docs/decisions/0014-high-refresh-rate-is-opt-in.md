# 0014. High refresh rate is opt-in

Status: accepted (2026-11-28)

## Context

Qt 6.11 renders at 60 Hz on iPhones and iPads with a 120 Hz display. It drives its windows
from a `CADisplayLink` without a preferred frame rate range, and it offers no setting and
no access to that link. On iPhone the app's `Info.plist` must also carry
`CADisableMinimumFrameDurationOnPhone`. Measured on an iPhone: the key alone gives 55 fps,
the range alone 57, both together 120.

The code that came from the experiment set the range by replacing
`-[CADisplayLink addToRunLoop:forMode:]` in a `+load` method, so it ran before `main()` in
every app that linked any module, for every display link of the process, without a way to
turn it off. It lived in the frame log's iOS file because the log reads the same links.

Options:

1. Keep it automatic. Nothing to do for the app, but a library that changes the behavior
   of a system class just by being linked surprises its users, also costs battery an app
   may not want to spend, and cannot be left out.
2. Make it an explicit call of the app, off by default.
3. Drop it and leave 120 Hz to each app. Every app would have to repeat the method
   replacement and its locking, which was found and tested on a device here.

## Decision

Option 2. `NativeExtras.Core` has a small C++ interface in `refreshrate.h`:

```cpp
void NativeExtras::setHighRefreshRateEnabled(bool enabled);
bool NativeExtras::isHighRefreshRateEnabled();
```

- Off by default. Linking a module changes no system class.
- The app calls it at the start of `main()`, before the `QGuiApplication` is constructed,
  because Qt adds its display link to the run loop while the application object is
  constructed and the request is made at that moment.
- The method is replaced with the first call that enables it, not before. The table of
  display links stays behind its lock, as before (UIKit adds links from a queue of its
  own).
- It lives in files of its own (`refreshrate.h`, `refreshrate_ios.mm`,
  `refreshrate_stub.cpp`). The frame log reads the display links through a private header
  (`refreshrate_p.h`) and does not own the replacement.
- Where a platform needs no request, the call does nothing.

## Consequences

- An app that wants 120 Hz on iOS needs one line in `main()` and, on iPhone, the
  `Info.plist` key. The gallery and the test host do both. Apps that relied on the
  automatic behavior now run at 60 Hz until they add the call.
- A call after the application object exists cannot reach Qt's display link; it warns
  instead of working partly. A missing `Info.plist` key on iPhone warns too.
- Turning it off at run time does not bring a running display link back to 60 Hz; it only
  stops requests for links created later. The documentation says so (`docs/core.md`).
- Once enabled, the replaced method stays for the life of the process, and it applies to
  all display links, not only Qt's. A Qt version that sets the range itself, or exposes
  its link, makes this code unnecessary; the interface can stay and do nothing.
- The frame log's `link=` and `mainLate=` fields exist only when the high refresh rate was
  enabled, since the display links are known only then.
