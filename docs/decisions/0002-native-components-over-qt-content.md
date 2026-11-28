# 0002. Put real native components over Qt content

Status: accepted (2026-11-28)

## Context

Users of a platform notice when a control only looks similar to the system's. On iOS 26
the tab bar, navigation bar and search field are made of Liquid Glass, which reacts to the
content beneath it. A drawn copy does not behave the same.

An experiment (https://github.com/TributeOne/qt-native-ios-shell) showed that the
combination works: Qt Quick renders the content at 120 Hz, and real UIKit bars lie on
top of it, with touches routed to whichever layer owns the point. The experiment also
recorded the pitfalls and their fixes, with measurements.

## Decision

Where the system offers a component users know, the modules show the system's own
component above the Qt content. They do not imitate it.

## Consequences

- Each such component needs a native backend per platform and a bridge to QML.
- Animations that span both layers (a page push moving the bar's title) must be driven
  from one clock. The experiment's findings on this carry over.
- Effects that depend on private system APIs are out of reach and are not faked.
