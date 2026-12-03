# Contributing

These conventions keep the repo predictable. They follow Qt's own practice wherever Qt has
one: the [Qt Coding Style](https://wiki.qt.io/Qt_Coding_Style), the
[Qt Coding Conventions](https://wiki.qt.io/Coding_Conventions) and the
[QML Coding Conventions](https://doc.qt.io/qt-6/qml-codingconventions.html). When this file
is silent, do what Qt does.

## Language

Everything in the repo is English: code, identifiers, comments, documentation, commit
messages, issues and pull requests.

## Scope

- A module is added only when a real app needs it. No features in advance.
- Each module is usable on its own. An app links only the modules it wants.
- One public interface per feature, with one backend per operating system underneath. The
  interface must not expose types of a single platform.
- A Qt Quick backend never imitates a native look (no fake Liquid Glass). It uses Qt Quick
  Controls as they are.

## Repository layout

```
src/<module>/          one directory per module, lowercase, one word
src/<module>/ios/      Swift sources of the iOS backend
src/<module>/android/  Java sources of the Android backend
examples/gallery/      the gallery app: one page per feature
tests/auto/            automated tests and their host app
tests/manual/          hand tests that need a device
tests/scenarios/       the gallery's scenarios and their program
tools/                 reference implementations, comparison scripts and start scripts
docs/                  documentation
docs/decisions/        decision records: what was decided and why
```

New top-level directories need a reason that none of the above covers.

## Naming

| Thing | Rule | Example |
|---|---|---|
| Module directory | lowercase, one word | `src/physics` |
| QML module URI | `NativeExtras.<Module>` | `NativeExtras.Physics` |
| CMake target to link | `NativeExtras::<Module>` | `NativeExtras::Physics` |
| C++ file | lowercase class name, no separators | `platformscroller.h`, `platformscroller.cpp` |
| Private header | suffix `_p.h` | `platformscroller_p.h` |
| Platform backend | suffix per platform; `_darwin` for iOS and macOS together | `mediasession_ios.mm`, `_macos.mm`, `_darwin.mm`, `_android.cpp`, `_linux.cpp`, `_stub.cpp` |
| Swift file | PascalCase, named after its main type | `MediaSessionController.swift` |
| Java file | PascalCase, named after its class | `SystemBackCallback.java` |
| QML file | PascalCase | `RouteFrame.qml` |
| Python tool | `snake_case.py` | `compare_physics.py` |
| Shell script | lowercase with hyphens | `run-scenarios.sh` |
| Documentation | lowercase with hyphens | `flutter-reference.md` |

- Public C++ classes live in the namespace `NativeExtras`. The prefix `Q` is reserved for
  Qt and is not used.
- Type names describe what the type does, not where its code came from. Product names
  (Flutter, Cupertino, Apple) do not appear in public type names.
- Classes and QML types are `PascalCase`, functions, properties and variables `camelCase`,
  members `m_camelCase`, enumerators `PascalCase` in scoped enums.
- Property change signals are named `<property>Changed`. Other signals describe what
  happened (`ended`) or what is asked for (`playRequested`).

## C++

- Qt Coding Style: 4 spaces, no tabs, at most 100 columns, `Type *name`, braces on their
  own line for functions and classes and attached for control statements.
- `.clang-format` in the repo root is the reference. Format the lines you touch; do not
  reformat a whole file in a change that does something else.
- `#pragma once` in headers. Include order: own header, this repo, Qt, standard library.
- Qt types and containers in public interfaces. No exceptions and no RTTI.
- Types exposed to QML use `QML_ELEMENT` (or `QML_SINGLETON`) and are declared in the
  module's `qt_add_qml_module`. Properties that are not meant to be overridden are `FINAL`.
- Comments say why, not what. They state the constraint the code works around.

## QML

- QML Coding Conventions, including the order inside an object: `id`, property
  declarations, signals, functions, property bindings, child objects, states, transitions.
- New QML passes `qmllint` without warnings. Use `required property` and typed properties
  instead of untyped lookups.

## Swift and Objective-C++

- Swift follows the [Swift API Design Guidelines](https://www.swift.org/documentation/api-design-guidelines/).
- Swift talks to C++ only through the module's `_ios.mm` file. No UIKit type leaves that
  file.
- Objective-C++ files are compiled with ARC.

## Java

- Android backends are written in Java, not Kotlin: Qt's Android build compiles Java as it
  is, and Kotlin would make every app that uses a module set up the Kotlin Gradle plugin
  ([decision 0017](docs/decisions/0017-java-for-android-backends.md)).
- Java talks to C++ only through the module's `_android.cpp` file. No Android type leaves
  that file.
- Java follows the [AOSP Java code style](https://source.android.com/docs/setup/contribute/code-style),
  as Qt's own Android code does: 4 spaces, at most 100 columns.

## CMake

- One `CMakeLists.txt` per module, declared with `nativeextras_add_module`. Modules are static libraries
  and declare their dependencies on each other explicitly.
- Platform sources are selected in CMake (`if(IOS)`), not with `#ifdef` in shared code.
- Options are prefixed `NATIVEEXTRAS_`.

## Code derived from other projects

- A file ported from another project keeps a header naming the project, the version it
  was ported from, the original copyright line and its license.
- The project is listed in `THIRD_PARTY_NOTICES.md` with its full license text.
- A port is checked against a reference of the original behavior in `tools/`, so a later
  version of the original can be compared again.

## Tests

- Behavior ported from a reference is tested by comparison against that reference, with
  numbers, not by eye.
- The gallery is driven through scenarios in `tests/scenarios`, on a harness fetched at a
  pinned commit ([decision 0023](docs/decisions/0023-gallery-scenarios-through-qt-quick-uitest.md)).
  A scenario finds items by `objectName` and uses touch input.
- Test code is not part of the shipped libraries.
- A change is done when the automated tests pass on the desktop and the iOS build links.
  Changes to native parts are also tested by hand on a device before a release.

## Decisions

A decision that shapes the project (a new module, an interface pattern, a license or
naming question) gets a record in `docs/decisions/`; see its README for the format.

## Commits

- One topic per commit. The summary line is imperative, capitalized, at most 70
  characters, without a period: `Add MPRIS backend for now-playing info`.
- The body says why the change is needed, wrapped at 72 columns.
- No personal data in the repo: no names, email addresses, team IDs, bundle IDs of real
  accounts or absolute home paths. Use `com.example.*` placeholders.

## License

Contributions are licensed under the BSD 3-Clause License (see `LICENSE`).
