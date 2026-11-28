# 0010. A new repo, separate from the experiment

Status: accepted (2026-11-28)

## Context

The experiment (https://github.com/TributeOne/qt-native-ios-shell) is one app shaped
like a music player. It answered whether the approach works and documents how it was
measured.

## Decision

The experiment stays as it is. This repo starts fresh and takes over its code module by
module: first the parts that were already independent of the app (frame clock, scroll
physics, page navigation, media), then the native bars after their interface has been
made general. The expanding player card of the experiment is left out for now: it was
the least clean part and is specific to one kind of app.

## Consequences

- The experiment remains the reference for findings and measurements.
- The native bars need a declarative interface (tabs, titles, buttons described in QML)
  before they can move over.
