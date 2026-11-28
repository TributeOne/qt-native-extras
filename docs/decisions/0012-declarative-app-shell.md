# 0012. The app shell is described in QML and follows the page navigator

Status: accepted (2026-11-28)

## Context

In the experiment the native bars were one singleton with fixed tabs and titles, and the
app kept them in step by hand: it called push and pop next to every push and pop of its
page stack, forwarded the transition values each frame, and counted back taps that
arrived during a back swipe. Every app would have to repeat that, and a second backend
made of Qt Quick Controls could not share it.

## Decision

`NativeExtras.Shell` has one declarative interface: `AppShell` with `ShellTab` children,
an optional `ShellAccessory`, `ShellAction`s, and `NavigationBar` attached properties on
the pages. The shell follows the `PageNavigator` of each tab by itself: it mirrors the
pages on every push and pop, forwards the transition values to the backend, and decides
when a tap on the bar's back button pops. The content of a tab fills the shell and the
bars lie over it; the shell reports what they cover as insets. Backends implement a
private C++ interface and never own state: the page stack in Qt is the truth, also for a
pop that the native back button asks for.

## Consequences

- `NativeExtras.Shell` depends on `NativeExtras.Navigation`.
- An app cannot drive the bars directly. A page stack that is not a `PageNavigator` gets
  a title and no back button until an app needs more.
- The automated tests use a third backend without bars to check that each page change
  reaches a backend exactly once.
