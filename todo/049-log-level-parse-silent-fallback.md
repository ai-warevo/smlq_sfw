# 049 — An unrecognised `LOG_LEVEL` silently becomes `INFO`

- **Priority:** Low
- **Category:** Configuration / Diagnostics

## Affected files & line numbers

- `app/src/env.cpp:22-30` — exact, case-sensitive matches; anything else returns `Info`.
- `app/src/app.cpp:40-43` — logs the raw input (`log_level={}`), not the level in effect.
- `app/tests/env_test.cpp:41-42` — tests lock in the silent fallback.
- `docs/ARCHITECTURE.md:150` — shows the level in lower case (`level = "info"`).

## Problem

`LOG_LEVEL=debug`, `LOG_LEVEL=Trace`, or `LOG_LEVEL=WARNING` all run at `Info`, and the start-up line reports the string the operator typed, which suggests the setting worked. `AGENTS.md` assigns `Warn` to "config key missing with fallback".

## Risk

An operator trying to capture a failure at `DEBUG` collects an `INFO` log and loses the reproduction.

## Acceptance Criteria

- [ ] Parsing is case-insensitive and returns an optional or `std::expected`; an unknown value produces a `Warn` naming the value and the fallback.
- [ ] The start-up record prints the effective level.
- [ ] Tests cover `debug`, `Debug`, `WARNING`, empty, and unset.
