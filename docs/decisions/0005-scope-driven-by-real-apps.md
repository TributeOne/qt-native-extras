# 0005. Only what a real app needs, shown in a gallery

Status: accepted (2026-11-28)

## Context

A general library can grow without limit and delay the apps it was meant for. At the
same time it should be useful to others and to more than one app.

## Decision

The modules are written to be general, but a module or feature enters the repo only
when a real app needs it. Others are welcome to add what their apps need. The repo
contains a gallery app with one page per feature instead of a demo of a particular kind
of app; each page is also the place where the feature is tested by hand.

## Consequences

- No features in advance, and no page in the gallery without a module behind it.
- The gallery lives in this repo (`examples/gallery`), so it always matches the modules.
