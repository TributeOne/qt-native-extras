# 0007. Implementation language: C++ and QML

Status: accepted (2026-11-28); "Kotlin on Android" superseded by
[0017](0017-java-for-android-backends.md)

## Context

The first app using the modules keeps its logic in Rust. The library could have been
written in Rust as well (through CXX-Qt), but its audience is Qt developers.

## Decision

The modules are written in C++ and QML. Platform backends use the platform's language
(Swift on iOS, Kotlin on Android) behind a thin bridge.

## Consequences

- Any Qt app can use the modules without a Rust toolchain.
- Apps with logic in other languages bind to the modules the same way they bind to Qt.
