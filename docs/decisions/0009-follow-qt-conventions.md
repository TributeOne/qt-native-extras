# 0009. Follow Qt's own conventions

Status: accepted (2026-11-28)

## Context

A library that extends Qt is read by people who know Qt's source. Conventions of its
own would be one more thing to learn and a source of drift.

## Decision

Repository layout, file naming, C++ and QML style follow Qt's practice
(`src/<module>`, `examples/`, `tests/auto`, `tests/manual`; lowercase file names after
the class; Qt Coding Style; QML Coding Conventions). `CONTRIBUTING.md` writes them down;
where it is silent, Qt's practice applies. Everything in the repo is English.

## Consequences

- Deviations need a change to `CONTRIBUTING.md`, not a local exception.
