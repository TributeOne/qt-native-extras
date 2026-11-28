# 0003. Port proven behavior from Flutter and verify it by measurement

Status: accepted (2026-11-28)

## Context

Flutter has already solved much of what Qt lacks on mobile: iOS scroll physics, page
transitions, gesture disambiguation, and many system interfaces. Flutter is licensed
under the BSD 3-Clause License, so its behavior and code may be reused with attribution.
Rewriting these from intuition would produce something that only feels roughly right.

## Decision

Where Flutter has a proven solution, it is ported to C++/QML rather than reinvented.
Every port is checked against a reference implementation of the original (in `tools/`)
with numbers, not by eye.

## Consequences

- Ported files keep a header naming Flutter, the version, the copyright line and the
  license. `THIRD_PARTY_NOTICES.md` carries the license text.
- The reference and the comparison scripts stay in the repo, so a port can be compared
  again when Flutter changes.
- Public type names describe the behavior and do not carry the name Flutter.
