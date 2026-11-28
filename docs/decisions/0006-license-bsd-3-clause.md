# 0006. License: BSD 3-Clause

Status: accepted (2026-11-28)

## Context

The library should be usable by as many Qt apps as possible, open or closed. The choice
was between MIT and BSD 3-Clause, which grant practically the same rights.

## Decision

BSD 3-Clause.

- The code ported from Flutter is BSD 3-Clause anyway, so the whole repo has one license.
- Its third clause forbids using the project's or contributors' names to promote derived
  products, which protects the project's name.

## Consequences

- Apps may use the modules under any license, as long as the license text is kept.
- Qt itself remains LGPLv3; this choice does not change an app's obligations towards Qt.
