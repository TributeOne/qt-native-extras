# 0008. Name and terminology

Status: accepted (2026-11-28)

## Context

The project should read as a natural addition to Qt, not as a brand of its own, and use
the words an experienced Qt developer expects.

## Decision

- The repo is called `qt-native-extras`. "Extras" follows Qt 5's platform add-ons
  (Qt Mac Extras, Qt Android Extras, Qt Windows Extras). "Native" names the subject:
  native feel, native components, native system services.
- The parts are called **modules** (QML URIs `NativeExtras.<Module>`), the
  per-platform implementations **backends**, and the example app the **gallery**.
- "Toolkit" is avoided because Qt itself is the toolkit. "Plugin" is avoided because in
  Qt it means a library loaded at run time.
- Type and target names do not start with `Qt` or `Q`, and the README states that the
  project is not affiliated with The Qt Company.

## Consequences

- The Qt trademark guidelines are to be checked before the first public release.
