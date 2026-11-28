# qt-native-extras

Add-on modules for Qt Quick: native feel, native components and native system services,
with one interface per feature and one backend per operating system. BSD-3-Clause.

This repo is public or meant to be published. Treat it as public at all times.

## Rules

- The conventions in @CONTRIBUTING.md are binding: layout, naming, code style, tests,
  commits. When they are silent, do what Qt itself does. Do not invent a new pattern when
  the repo already has one.
- Everything written into the repo is English, including commit messages, even when the
  conversation with the user is in another language.
- Commits only after the user approved them in the current task. Show the diff summary
  and the commit message first. Never push or change anything on GitHub without being
  asked.
- No personal data in any file or commit: no real names, email addresses, Apple team IDs,
  personal bundle IDs or absolute home paths.
- Add nothing in advance. A module or feature enters the repo when an app needs it.
- Before adding a file or directory, check where CONTRIBUTING.md puts it. If no rule
  fits, ask instead of creating a new place.
- When a decision that shapes the project is made with the user, add a record to
  `docs/decisions/` (context, decision, consequences) in the same task.
- If a convention turns out to be wrong or missing, propose a change to CONTRIBUTING.md
  instead of deviating silently.

## Verifying a change

- Desktop: build for macOS and run the comparison scripts in `tools/`.
- iOS: the build must link (`xcodebuild ... CODE_SIGNING_ALLOWED=NO build`).
- Report what was run and what was not. Device tests are done by the user by hand.
