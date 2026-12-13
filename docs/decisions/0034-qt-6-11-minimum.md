# 0034. Qt 6.11 is the oldest version

Status: accepted (2026-12-13)

## Context

CMake asked for Qt 6.8, but nobody had built or tested the modules with it: the work is done with
6.11.3. Built and tested on Linux with Qt's own packages:

| Qt | Result |
|---|---|
| 6.8.2 | tests of the focus, popups and text fields fail |
| 6.9.0 | a mouse test of the scroller's `pressThrough` and a text field's test fail |
| 6.10.0 | a quick tap on Qt Quick Controls' `TextField` in a scroller does not focus it |
| 6.11.0, 6.11.3 | all tests pass |

Besides, `TextInput.positionAt()` can be called from C++ since 6.11 only, and the code had a second
way for older versions.

## Decision

The oldest supported version is 6.11, in CMake and in the documentation. The code for older
versions goes away. No workaround is written for them.

## Consequences

- An app on an older Qt is refused when CMake configures, instead of misbehaving later.
- Raising or lowering the minimum again needs a run of the tests with the first release of that
  version, not only with the newest.
