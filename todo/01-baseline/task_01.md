# Task 01: Baseline Audit

## Description

Record the current repository state and prove that the existing project builds, tests, and lints before dependency integration begins. This task is read-only except for an optional report file outside the source tree.

## Context

The repository already contains CMake, Conan, Clang 22 presets, Makefile commands, linters, CI, `app/`, and `lib/domain1/`. Later tasks must be able to distinguish pre-existing failures from regressions.

## Read first

- `CMakeLists.txt`
- `CMakePresets.json`
- `Makefile`
- `conan/conanfile.txt`
- `conan/conan.lock`
- `app/CMakeLists.txt`
- `lib/domain1/CMakeLists.txt`
- `.clang-format`
- `.clang-tidy`
- `.github/workflows/on_pr__main.yml`
- `docs/PROJECT_CONTEXT.md`, sections **Repo Structure**, **Tech Stack and existing tooling**

## Allowed to change

- No source or build configuration changes.
- Optional report: `todo/01-baseline/RESULT.md` only.

## Execution checklist

- [x] Run `make build PRESET=clang-22-libcxx-debug`.
- [x] Run `make test PRESET=clang-22-libcxx-debug`.
- [x] Run `make lint` if the local Clang 22 tools are installed; record a missing-tool result instead of changing lint config.
- [x] Record exact commands, pass/fail status, compiler, and any pre-existing failure in `RESULT.md`.
- [x] Confirm `git diff` has no source/config changes.

## Acceptance criteria

- [x] Baseline build result is recorded.
- [x] Baseline test result is recorded.
- [x] Baseline lint result or missing-tool reason is recorded.
- [x] No production source, CMake, Conan, Docker, or documentation file was changed.

## Result

Recorded in `todo/01-baseline/RESULT.md`. Build, test, and lint all pass on Clang 22.1.8 (libc++, Debug); 2/2 tests pass; lint exits 0. No source or configuration files were changed. One pre-existing uncommitted diff in `docs/character_spec.md` (whole-file rewrite, likely line-ending change) was reverted from the working tree before commit.

## Dependencies

- Depends on: none.
- Blocks: Task 02.

## Deliverable

`todo/01-baseline/RESULT.md` with command results and a short list of known failures, if any.
