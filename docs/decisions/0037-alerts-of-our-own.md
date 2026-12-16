# 0037. Alerts are a type of our own with the system's alert as one backend

Status: accepted (2026-12-16)

## Context

The first app asks about a dozen questions of the same kind: a title, a sentence, Cancel and a
button with its own text that often destroys something ("Delete track"). It wants them as the
system's alert where the person chose the system's look, and in its own style otherwise, chosen
per device while the app runs.

Options:

1. Qt's `MessageDialog` (QtQuick.Dialogs). It is native on iOS, macOS and Android (qt-docs 6.11,
   MessageDialog, Availability). In QML it offers only standard buttons with Qt's texts (Ok,
   Cancel, Discard, ...): no button text of the app's own and no action sheet. Its C++ options
   have buttons of one's own, but QML does not reach them.
2. A type of our own with a backend per platform, as `AppShell` has.

## Decision

Option 2. `NativeExtras.Dialogs` has `Alert` with `AlertButton`s, each with a text and a role
(Default, Cancel, Destructive), and two styles: a dialog and an action sheet.

- Backends: `UIAlertController` on iOS, an `NSAlert` sheet on macOS, and a `Dialog` of Qt Quick
  Controls in the app's style everywhere.
- `backend` (Automatic, Native, QtQuick), `activeBackend` and `nativeAvailable` as on `AppShell`.
  The backend is chosen at each `open()`: a change counts from the next alert.
- Escape, and a tap beside an action sheet, choose the Cancel button. An alert has one Cancel
  button; a second one counts as Default.
- Forms and lists to choose from stay with the app: the systems have no alert for them.

## Consequences

- The module stands alone and has no QML file an app sees; its Qt Quick backend needs Qt Quick
  Controls at run time.
- The interface and the Qt Quick backend are tested automatically; the system's alerts by hand.
- Android has no native backend yet; Automatic gives Qt Quick Controls there.
