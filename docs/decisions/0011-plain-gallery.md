# 0011. A plain gallery, separate from the test host

Status: accepted (2026-11-28)

## Context

The experiment's app was a dark, styled music demo with dozens of command-line switches.
It showed the result well but was hard to read as an example, and its look said nothing
about the modules.

## Decision

The gallery (`examples/gallery`) is as plain and regular as possible:

- No colors of its own. Light or dark comes from the system, the look from the default
  Qt Quick Controls style.
- One file per page, one feature per page. The start page is a list generated from a
  single table of pages, so a new page is one file and one entry.
- Neutral placeholder content only ("Item 1"), no demo data.
- No command-line switches. What can be changed is a control on the page.
- No test code. The automated tests keep their own host app in `tests/auto`, which is a
  tool and not an example.

## Consequences

- The gallery doubles as the reference for how an app uses each module.
- Diagnostics that need switches or logging stay in the test host.
