# 040 — Makefile defaults to an MSVC preset and deletes `CMakeUserPresets.json`

- **Priority:** Low
- **Category:** Build / Developer experience

## Affected files & line numbers

- `Makefile:2` — `PRESET ?= msvc-debug`.
- `Makefile:103` — `rm -f CMakeUserPresets.json` in the `build` recipe.
- `Makefile:43` — `help` is the default goal.
- `AGENTS.md:152` — "run `make format && make build && make test && make lint` on every change" (no `PRESET`).
- `.gitignore:63` — `CMakeUserPresets.json` is an ignored, user-owned file.

## Problem

On Linux, the mandatory command sequence from `AGENTS.md` selects `msvc-debug` and fails in `conan install` with a Windows profile. Every `make build` deletes the developer's personal CMake presets file without notice; the file is untracked, so it cannot be recovered from Git. `rm -f` is also unavailable in a plain Windows shell, the platform the default preset targets.

## Risk

Lost local configuration; a failing first build for every new contributor and agent.

## Acceptance Criteria

- [ ] The default `PRESET` is chosen from the host (`msvc-debug` on Windows, the `AGENTS.md` preset elsewhere).
- [ ] `make build` does not delete or modify `CMakeUserPresets.json`; if Conan's generated presets are the reason, the Conan generator is configured not to write that file.
- [ ] The command sequence in `AGENTS.md:152` works verbatim on a clean Linux checkout.
