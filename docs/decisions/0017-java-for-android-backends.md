# 0017. Android backends are written in Java

Status: accepted (2026-11-28)

## Context

[Decision 0007](0007-implementation-language-cpp-qml.md) says that platform backends use
the platform's language and names Kotlin for Android. That was written before any Android
work, and Kotlin was not weighed against Java.

The first Android code is small: a callback for the system's back gesture that forwards to
C++. The modules are static libraries, so their Android code is compiled as part of the
app that links them, by the Gradle project Qt generates for that app. That project
compiles Java as it is. For Kotlin, every app using a module would have to add the Kotlin
Gradle plugin to its own Android package.

The iOS backends keep their Swift sources in `src/<module>/ios/`. Android code had no
place yet.

## Decision

Android backends are written in Java. The sources live in `src/<module>/android/`. Java
talks to C++ only through the module's `_android.cpp` file, like Swift through the
`_ios.mm` file, and no Android type appears in a public interface.

This replaces the words "Kotlin on Android" of decision 0007; the rest of it stands.

## Consequences

- An app gets a module's Android backend without changing its Gradle setup.
- Java is more verbose than Kotlin. The backends are thin bridges, so this costs little.
- If a backend ever needs something only Kotlin offers (coroutines, Compose), that is a
  new decision.
