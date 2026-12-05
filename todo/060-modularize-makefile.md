# 060 — Modularize the Makefile without changing its build contract

## Context

`Makefile` is about 287 lines and currently combines Conan dependency installation and stamps, lockfile validation, CMake configure/build/install, tests and sanitizers, coverage, formatting, linting, cleanup, and smoke checks. Several targets contain multi-line shell recipes with `set -e`, loops, quoting, and `dash`-compatible error handling. The file is still the public build contract used by local development, GitHub Actions, and Docker image layers.

The CI workflows invoke `make build`, `make test`, `make smoke`, `make lint`, and `make deps`; Windows installs GNU Make through Chocolatey and runs the same contract from the shared workflow. The Docker build stages copy `Makefile` before source files so dependency recipes remain cacheable. A refactor must preserve those interfaces and avoid introducing another task-runner dependency.

## Options considered

### Include `mk/*.mk` files (recommended)

Keep a small root `Makefile` with shared variables, include order, and the existing public targets. Move cohesive definitions into files such as `mk/deps.mk`, `mk/build.mk`, `mk/test.mk`, and `mk/quality.mk`. This keeps GNU Make as the only orchestrator, preserves CI and Docker commands, and lets each concern be reviewed independently. The include files must use the same GNU Make and POSIX shell features already supported by Linux and Windows Git Bash.

### Extract selected recipes into `scripts/`

Move only genuinely complex shell workflows, such as lock validation, lint coverage checks, or coverage report generation, to small POSIX `/bin/sh` scripts when that improves quoting, diagnostics, or error handling. This can make `set -e` behavior easier to audit, but adds files that Docker and CI must copy or provide before targets run. Simple recipes should remain in Make to avoid unnecessary indirection.

### Adopt another task runner

`just`, Task, Python CLI tooling, or a similar replacement could offer cleaner syntax, but would add installation and cache requirements to Linux CI, Docker images, and Windows setup. Existing workflows and operator documentation would still need a `make` compatibility layer. This option adds tool overhead without improving the required public contract, so it is rejected.

## Scope

Refactor the Makefile into responsibility-focused `mk/*.mk` includes while keeping the root `Makefile` as the stable entry point. Use scripts only for multi-line shell logic where the extraction makes POSIX and `dash` behavior easier to verify. Preserve the current Conan stamp and lockfile flow, CMake preset/build/install flow, test labels and arguments, sanitizer and coverage presets, lint-tree checks, installed-binary smoke checks, and diagnostic messages and exit behavior where callers rely on them.

Keep the existing target names and supported overrides, including `PRESET`, `DOMAIN`, `CTEST_ARGS`, `CTEST_JOBS`, Conan settings, compiler and lint tool variables, sanitizer and coverage presets, and report paths. Do not add a new required tool or change the Docker dependency-layer contract. Update documentation only where the file layout or invocation behavior needs clarification.

## Acceptance Criteria

- [ ] The root `Makefile` becomes a thin public entry point and the implementation is divided into focused `mk/*.mk` files by responsibility; each include has one clear ownership area.
- [ ] Any extracted `scripts/` recipes are limited to genuinely complex shell workflows, use the repository's supported POSIX shell environment, remain safe under `dash`, and preserve failure status and actionable diagnostics.
- [ ] All existing public targets remain available with the same names and default behavior, including `help`, `deps`, `ext-deps`, `format`, `lint`, `configure`, `build`, `test`, `ctest-only`, `quick`, `gate`, `asan`, `tsan`, `coverage`, `clean`, `install`, `update-deps`, `create-deps`, `run`, `lock`, `lock-check`, and `smoke`.
- [ ] Existing variable overrides remain supported, including `PRESET`, `DOMAIN`, `CTEST_ARGS`, `CTEST_JOBS`, Conan variables, compiler and lint tool variables, sanitizer and coverage presets, and coverage output paths.
- [ ] Conan dependency stamps, partial lockfile handling, sibling dependency installation, CMake configure/build/install paths, test labels, sanitizer invocation, coverage generation, lint checks, and installed-binary smoke checks retain their current semantics and exit behavior.
- [ ] The refactored entry point works with GNU Make on Linux and Windows Git Bash without requiring Bash-only syntax or a new task-runner installation.
- [ ] GitHub Actions invocations continue to work unchanged, including `make build`, `make test`, `make smoke`, `make lint`, and `make deps`; Windows setup continues to need only the existing GNU Make installation.
- [ ] Docker dependency layers continue to copy the complete build orchestration inputs before source files and retain their dependency cache behavior for the CI and development images.
- [ ] `make gate PRESET=clang-22-libcxx-debug` passes.
- [ ] `make test PRESET=gcc-15-debug` passes.
- [ ] `make smoke` passes against the installed binary and requires no credentials or `config.json`.
- [ ] The change does not modify unrelated working-tree files, add a new required dependency, or weaken existing validation and error handling.

## Deliverable

A responsibility-focused `mk/*.mk` Makefile structure, with only justified POSIX helper scripts, that preserves the existing GNU Make contract across local development, CI, Docker, Linux, and Windows.