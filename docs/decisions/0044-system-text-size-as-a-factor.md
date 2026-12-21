# 0044. The system's text size is a factor in `NativeExtras.Text`

Status: accepted (2026-12-21)

## Context

An app built on the toolkit sets its own pixel sizes for text (a style's type scale, a
title, a row), as Flutter apps do. Those sizes did not follow the text size the user chose in
the system's settings: on iOS, Dynamic Type (`UIApplication.preferredContentSizeCategory`),
which can change while the app runs. Flutter gives apps that setting as one number,
`MediaQuery.textScaleFactor`, which its iOS engine derives from the content size category
with a fixed table (`FlutterViewController.mm`, `textScaleFactor`, Flutter 3.41.7, lines
2288-2345).

Qt's own theme fonts already follow Dynamic Type on iOS when an app sets no font: Qt maps
them to UIKit's text styles (`qcoretextfontdatabase.mm`) and builds its font database again
at `UIContentSizeCategoryDidChangeNotification` (`qiostheme.mm`). That covers only text in
Qt's default font, not sizes an app or a style sets in pixels.

Where it belongs: `NativeExtras.Text` held the system's parts for a text selection
([0040](0040-system-edit-menu-for-qt-text.md)). A module of its own for one singleton would be
a module more for an app to link; Shell holds the window's matters (bars, the keyboard's
inset) and depends on Core, Physics and Navigation, which an app that only wants the text size
does not need.

## Decision

- `NativeExtras.Text` covers text in general: next to the selection parts it has `TextScale`,
  a read-only QML singleton with `factor` (qreal) and `category` (string).
- On iOS `factor` is the Flutter engine's table: the body size of the step (14, 15, 16, 17,
  19, 21, 23; 28, 33, 40, 47, 53 for the accessibility steps) over 17, the default step
  "large". Linear, without a limit, with the accessibility steps whether or not the app asks
  for them, and 1.0 for a step the table does not know, as in Flutter. `category` names the
  step, empty when unknown.
- The step is read when an instance is created and again at
  `UIContentSizeCategoryDidChangeNotification`, observed once for the process's life on the
  main queue. In an app extension (an `NSExtension` key in the bundle's Info.plist, as Flutter
  tells it) nothing is read: the factor stays at 1.0. On the other platforms the factor is
  1.0 and the category empty.
- Every live instance follows the setting, not only the last one created: QML makes one
  singleton per engine, and an app with two engines (or a test) must see the same value in
  both. The shared part keeps the list of instances and the last step; the platform part only
  delivers the step.
- `factor` is meant for the pixel sizes an app or a style sets itself. The documentation says
  that applied on top of Qt's default font it scales twice, since Qt's theme fonts follow
  Dynamic Type already.

The check is a Qt Test with Flutter's literal numbers (`tests/auto/textscaletest.cpp`, each
step against the engine's size over 17), not a reference script in `tools/` as other ports
have ([0003](0003-port-from-flutter-and-verify.md)). The table is a constant: there is no
behavior over time to simulate, so a script would hold the same twelve numbers as the test.
A later Flutter version is compared by reading the same function again; the reference
document gives its path and lines (`docs/flutter-reference.md`, section 20).

## Consequences

- Apps scale their own sizes with `TextScale.factor`, and follow a change of the setting
  without a restart.
- The table and the change signals are tested on the desktop; reading the setting and its
  notification on iOS is a hand test on a device (`tests/manual/text.md`).
- Text in Qt's default font is not touched; an app that mixes its own sizes with Qt's default
  font has to leave the latter unscaled.
- A step a later iOS adds reads as unknown (factor 1.0) until the table is extended.
- No other platform follows a text size yet; Android's font scale would come as another
  backend of the same interface when an app needs it.
