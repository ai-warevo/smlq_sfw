# 001 — Every build re-packages `tpl` and `tobus`

- **Priority:** Low
- **Category:** Build performance

## Affected files & line numbers

- `Makefile:59-61` — `create-deps` runs `conan create ../tpl` and `conan create ../tobus`.
- `Makefile:69-72` — `install` always invokes `create-deps`.
- `Makefile:74` — `deps: install`.
- `Makefile:102,108` — `build: deps`, `test: build`.
- `Makefile:98,112-113,126-128` — `lint`, `asan`, `tsan`, `coverage` call `build` and then `test`, which calls `build` again.

## Problem

`make test` runs two `conan create` invocations, a `conan install`, a CMake configure, a build, and an install before the first test starts, even when nothing changed. `make asan` and `make coverage` do all of it twice. The edit–test loop is dominated by dependency packaging.

## Risk

Slow feedback discourages running the full local check sequence that `AGENTS.md` requires.

## Acceptance Criteria

- [ ] `make build` and `make test` with unchanged dependencies perform no `conan create` and no `conan install` (stamp files or an explicit `make deps` step).
- [ ] `asan`, `tsan`, and `coverage` build once.
- [ ] A no-op `make test` on a built tree starts tests within seconds; the README states when `make deps` must be re-run.
