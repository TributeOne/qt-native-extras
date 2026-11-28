# 0001. Build on Qt

Status: accepted (2026-11-28)

## Context

The apps this project serves must run on Linux, Windows, macOS, iOS and Android from one
code base, feel at home on each of them, and stay lean. The candidates were Flutter, React
Native, GTK and Qt.

- Flutter draws every pixel itself. Real system components such as the iOS 26 Liquid
  Glass bars exist there only as imitations or through costly platform views.
- React Native brings a JavaScript runtime.
- GTK does not target iOS or Android.
- Qt covers all five platforms, draws its content on the GPU like Flutter does, and still
  lets native views sit on top of that content. It is also the base of KDE Plasma, so an
  open-source app built with it has a community on Linux.

## Decision

Qt (Qt Quick/QML) is the foundation. This project fills the gaps Qt leaves instead of
starting another framework.

## Consequences

- Qt is LGPLv3 and linked statically on iOS. Apps that use these modules must meet the
  LGPL's relinking requirement there, which is simplest when the app is open source.
- Qt's mobile behavior (scroll feel, page transitions, system integration) is weaker
  than Flutter's. Closing that gap is the purpose of this project.
