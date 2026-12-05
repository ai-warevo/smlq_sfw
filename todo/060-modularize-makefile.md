# 060 — Keep Make thin with Python 3 stdlib helpers

## Context

The root `Makefile` is the public build contract for local development, GitHub Actions, and Docker image layers. It owns Conan dependency installation and stamps, lockfile checks, CMake configure/build/install, tests and sanitizers, coverage, formatting, linting, cleanup, and smoke checks. Several of its recipes contain multi-line shell logic whose quoting and error behavior are difficult to maintain portably.

Python 3 is already present in every supported environment because Conan runs on it, including Linux, Windows, Docker, and CI. Keep GNU Make for dependency tracking and public target orchestration, and use small Python 3 standard-library scripts for complex multi-step behavior. This avoids adding `mk/*.mk` includes, shell-specific recipe complexity, or any new pip dependency.

GitHub Actions invokes `make build`, `make test`, `make smoke`, `make lint`, and `make deps`; Windows installs GNU Make and uses the same contract. Docker dependency layers copy build inputs before C++ sources to retain cacheability. The refactor must preserve those interfaces and cache boundaries.

## Options considered

### Thin root `Makefile` with `scripts/*.py` helpers (recommended)

Keep all public targets, variables, native Make prerequisites, and file-stamp rules in the root `Makefile`. Leave short, straightforward commands as Make recipes; delegate complex workflows—such as lint coverage and other-OS syntax checks, lockfile generation/comparison, coverage generation, smoke assertions, and dependency/sibling checks—to small single-responsibility scripts under `scripts/`. Use only Python 3 standard-library modules (including `argparse`, `pathlib`, `subprocess`, `json`, `sys`, and `re`), pass subprocess arguments without shell-string construction, and add no external pip dependencies. Select `python3` on Linux and `python` on Windows, with a documented Make variable override if callers need a different executable.

Keep `.deps.stamp` and `.configure.stamp` as native GNU Make file targets with their existing prerequisite relationships. Make itself then decides whether work is needed: when a stamp is current, no recipe runs and Python is not invoked. Dockerfiles copy `Makefile` and `scripts/` into the dependency layer before source files, so changes to build orchestration invalidate the layer when necessary without making C++ source changes invalidate it.

### Split implementation across `mk/*.mk` files

Make includes can organize Make-specific definitions, but they do not remove complex shell handling or make those recipes cross-platform. This task does not introduce `mk/*.mk` files; keep the public contract and its native stamps together in the root `Makefile` and move multi-step logic to Python helpers instead.

### Keep complex recipes in POSIX shell or add another task runner

POSIX `dash` recipes retain quoting and platform concerns, while another task runner would add installation and compatibility costs to Linux CI, Docker, and Windows. Neither is needed: Python 3 is already guaranteed and GNU Make remains the caller-facing interface.

## Scope

Keep the root `Makefile` thin and fast: retain target declarations, variables, Make-native dependency/stamp logic, and simple command invocations; move complex multi-line workflows into small, single-responsibility `scripts/*.py` modules using only Python 3 standard library. No `mk/*.mk` files, shell scripts, or external pip packages are part of this design. Python subprocess calls must use argument lists (not `shell=True` or assembled shell commands), preserve tool exit codes, and provide actionable diagnostics.

Preserve `.deps.stamp` and `.configure.stamp` as native GNU Make file targets and retain their current prerequisites and invalidation behavior. An up-to-date invocation of `make deps` or `make configure` must be resolved by Make without starting Python. Keep the Conan partial-lock workflow; CMake configure/build/install flow; test labels, arguments, and jobs; sanitizer and coverage presets; lint-tree and `compile_commands.json` coverage checks; installed-binary smoke assertions; and existing diagnostics and exit behavior.

The helper scripts should cover the complex workflows, including lint's source coverage and `OTHER_OS_TWIN_SOURCES` syntax-check/OS-header skips, `lock` and `lock-check`, coverage, smoke, and `deps`/`install` sibling checks. Preserve all 22 public targets: `help`, `deps`, `ext-deps`, `format`, `lint`, `configure`, `build`, `test`, `ctest-only`, `quick`, `gate`, `asan`, `tsan`, `coverage`, `clean`, `install`, `update-deps`, `create-deps`, `run`, `lock`, `lock-check`, and `smoke`.

Retain all existing variable overrides and defaults, including `PRESET`, `DOMAIN`, `CTEST_ARGS`, `CTEST_JOBS`, Conan file/lock/profile/build settings, clang and lint tool/target variables, `TSAN_SETARCH`, sanitizer and coverage presets, `GCOV`, `GCOVR_*`, and coverage report paths. Preserve existing GitHub Actions commands and Windows GNU Make usage. Update Dockerfiles to copy `Makefile` and `scripts/` before C++ sources in dependency-caching stages, while keeping Conan metadata and sibling recipe availability in the appropriate layers. Verify the launcher choice and path/subprocess behavior on Linux and Windows.

## Acceptance Criteria

- [ ] The root `Makefile` remains the thin GNU Make entry point; complex multi-line workflows are delegated to small, single-responsibility `scripts/*.py` helpers. No `mk/*.mk` files, shell scripts, task runner, or external Python package is introduced.
- [ ] Helpers use only the Python 3 standard library and invoke external tools with subprocess argument lists; failures preserve nonzero status and useful diagnostics.
- [ ] `.deps.stamp` and `.configure.stamp` remain native GNU Make file targets with the existing prerequisite and invalidation semantics. When each stamp is up to date, Make skips its recipe and does not invoke Python.
- [ ] The 22 public targets remain available with their existing names and behavior: `help`, `deps`, `ext-deps`, `format`, `lint`, `configure`, `build`, `test`, `ctest-only`, `quick`, `gate`, `asan`, `tsan`, `coverage`, `clean`, `install`, `update-deps`, `create-deps`, `run`, `lock`, `lock-check`, and `smoke`.
- [ ] All existing variable overrides/defaults remain supported, including preset/domain and CTest arguments/jobs, Conan/profile settings, compiler/lint tools and targets, sanitizer settings, gcov/gcovr options, filters/exclusions, and report paths.
- [ ] The lint helper retains clang-format checks, `compile_commands.json` coverage checks, `OTHER_OS_TWIN_SOURCES` syntax checks, OS-specific header/CRT skips, and lint target output coverage validation.
- [ ] Lock generation/checking, dependency and sibling checks, coverage generation, and smoke validation retain their current behavior, diagnostics, and exit status; smoke needs no credentials or `config.json`.
- [ ] Linux uses `python3` and Windows uses `python` (or the documented Make override); all scripts run on both platforms using Python 3 standard library behavior.
- [ ] Dockerfiles copy `Makefile` and `scripts/` before C++ sources in dependency-caching stages; dependency layers remain cached across C++ source-only changes. Existing GitHub Actions Make invocations and Windows GNU Make setup continue to work unchanged.
- [ ] `make gate PRESET=clang-22-libcxx-debug`, `make test PRESET=gcc-15-debug`, and `make smoke` pass.
- [ ] The implementation preserves validation and error handling and modifies no unrelated files.

## Deliverable

A thin, cross-platform root `Makefile` with the full existing Make contract and native, zero-overhead `.deps.stamp` / `.configure.stamp` checks, plus small Python 3 standard-library helpers under `scripts/` for complex multi-step recipes. Docker and CI continue to use the same public Make interface and retain dependency-layer caching.