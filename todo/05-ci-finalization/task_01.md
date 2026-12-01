# Task 05: Finalize CI

## Description

Verify and minimally extend the existing CI so it covers the integrated dependencies and Docker workflow. Reuse shared workflows and existing commands; do not replace working lint/build/test infrastructure.

## Context

The repository already has `.clang-format`, `.clang-tidy`, Conan profiles, Makefile targets, and shared GitHub Actions workflows. Clang 22 is the primary path; Clang 22/libstdc++, GCC 15, and MSVC remain supported. This task closes only gaps revealed by Tasks 02–04.

## Read first

- `todo/04-docker-compose/task_01.md`
- `.github/workflows/on_pr__main.yml`
- `.github/workflows/on_push__main_build_n_coverage.yml`
- `.github/workflows/on_push__main_docker.yml`
- `.github/workflows/on_wfd__release.yml`
- `Makefile`
- `.clang-format`
- `.clang-tidy`
- `CMakePresets.json`
- `docs/mvp_infra.md`, **Code quality and CI**

## Allowed to change

- `.github/workflows/**`
- `Makefile` only when a real missing command is proven
- `docker/**` only for CI cache/build wiring

Do not duplicate existing lint config or change application source/CMake unless a build failure from Task 04 proves it necessary; if so, stop and report the dependency to the parent.

## Execution checklist

- [ ] Run `make lint` using the Clang 22 lint preset.
- [ ] Run `make build PRESET=clang-22-libcxx-debug`.
- [ ] Run `make test PRESET=clang-22-libcxx-debug`.
- [ ] Run coverage if the environment provides `gcovr` and GCC 15.
- [ ] Confirm PR workflow calls lint, build, test, and coverage.
- [ ] Confirm Docker workflow sees the new image files and cache keys include dependency/image changes.
- [ ] Keep secrets and real Telegram/LLM services out of CI.
- [ ] Inspect the workflow diff for duplicated jobs or unsupported action inputs.

## Acceptance criteria

- [ ] Existing lint/build/test workflows still execute with current targets.
- [ ] Clang 22/libc++ is the documented primary CI path; no Clang 18 job is added.
- [ ] Docker changes are covered by the appropriate workflow path.
- [ ] No duplicate `.clang-format`/`.clang-tidy` configuration was created.

## Dependencies

- Depends on: Task 04.
- Blocks: Task 06.

## Deliverable

CI diff only where needed, plus local command results and a short explanation of unchanged existing gates.
