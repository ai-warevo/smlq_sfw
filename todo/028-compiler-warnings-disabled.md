# 028 — No compiler warning flags are enabled

- **Priority:** Medium
- **Category:** Build / Code quality

## Affected files & line numbers

- `CMakeLists.txt:9-11` — only the language standard is configured.
- `cmake/aw_smlq_sfw__add_domain.cmake:7-20` — domain targets get no compile options.
- `app/CMakeLists.txt:1-27` — same for the app targets.
- `CMakePresets.json:8-36` — presets add no warning flags.
- `conan/profiles/*` — no warning flags.

Evidence: `build/*/compile_commands.json` entries contain only `-g -std=c++23` (plus `-stdlib=libc++`); there is no `-W` option.

## Problem

The project compiles with compiler default diagnostics. Clang-tidy runs only in `make lint`, only with the clang/libc++ preset, and only over `.cpp` files. GCC- and MSVC-specific diagnostics, and whole warning classes (`-Wshadow`, `-Wconversion`, `-Wunused`, `-Wthread-safety`), are never seen. Example already present: `capture_event` in `lib/brain/tests/test_orchestrator.cpp:17-24` is an unused function.

## Risk

Defects that compilers report for free (narrowing such as the `int` user id in task 002, unused results, shadowing) reach review undetected.

## Acceptance Criteria

- [ ] A single CMake helper applies project warning flags to every first-party target: `-Wall -Wextra -Wpedantic -Wshadow -Wconversion -Wsign-conversion` for GCC/Clang and `/W4 /permissive-` for MSVC.
- [ ] Warnings are errors in CI (a cache option such as `SMLQ_WARNINGS_AS_ERRORS`, default `ON` in CI presets).
- [ ] Third-party headers (TDLib, tobus, tpl, spdlog, fmt, Catch2) are consumed as `SYSTEM` includes so their warnings do not fail the build.
- [ ] All presets in `CMakePresets.json` build warning-free.
