# 0015. Keep the name `qt-native-extras`

Status: accepted (2026-11-28)

## Context

Record 0008 left the Qt trademark policy to be checked before the first public release.
The policy (https://www.qt.io/trademark/) allows descriptive use of the word mark and
gives "ABC Tool for Qt" as its example for tools made for use with Qt. It prohibits use
of the mark "in conjunction with your company name or another name" without written
permission, and the spelling "QT". It says nothing explicit about lowercase repository
names of the form `qt-something`, which are common among open-source projects.

The alternative considered was the name "Native Extras for Qt" with the repository
`native-extras-for-qt`, which matches the policy's example exactly.

## Decision

The repository keeps the name `qt-native-extras`. The prose describes the project as
add-on modules for Qt, the README states that it is not affiliated with or endorsed by
The Qt Company, and no module, type or target name starts with `Qt` or `Q`.

## Consequences

- The name is a descriptive use in a form the policy does not explicitly cover. If The
  Qt Company objects, the fallback is the "for Qt" form; only the repository name and
  the documentation would change, since the code uses `NativeExtras` throughout.
- "Qt" is always written with a lowercase t in prose.
