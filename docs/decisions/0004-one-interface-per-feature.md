# 0004. One interface per feature, one backend per platform

Status: accepted (2026-11-28)

## Context

An app should say what it wants ("a navigation bar with this title", "this track is
playing") once, not once per operating system. Not every platform has a native
counterpart for every component, and some users prefer Qt's own controls.

## Decision

Each feature has one public interface in QML/C++. Underneath sits one backend per
platform: a native one where the system offers the component or service, and a Qt Quick
one elsewhere. The Qt Quick backend uses Qt Quick Controls as they are and never
imitates a native look. An app may let its users choose between the native and the Qt
Quick backend.

## Consequences

- Interfaces must not expose types of a single platform.
- A backend is written when a platform is actually targeted, but the interface is
  designed from the start so that both kinds of backend fit.
- This mirrors the federated plugin pattern used by Flutter.
