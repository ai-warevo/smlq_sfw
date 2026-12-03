# 029 — ASan/UBSan/TSan run only in the manual release workflow

- **Priority:** Medium
- **Category:** CI / Testing

## Affected files & line numbers

- `.github/workflows/on_pr__main.yml:31-52` — jobs: `build`, `coverage`; no sanitizer job.
- `.github/workflows/on_push__main_build_n_coverage.yml:29-58` — same.
- `.github/workflows/on_wfd__release.yml:65-74` — the only sanitizer job, `workflow_dispatch` only.
- `CMakePresets.json:67-86` — `gcc-15-asan` and `gcc-15-tsan` presets exist; `-fno-sanitize=vptr` is set for ASan.
- `Makefile:111-121` — `make asan`, `make tsan`.

## Problem

The code base is multi-threaded by construction (TDLib receive thread, `aw::tpl` pool, signal handling), and the audit found a data race (task 012) and a use-after-free (task 003). Neither can be caught before merge because sanitizers run only when a release is started by hand — the latest possible moment.

## Risk

Memory and threading defects are found at release time or in production instead of in the pull request that introduced them.

## Acceptance Criteria

- [ ] The pull-request workflow runs `make asan` and `make tsan` (shared sanitizer workflow) and both are required checks.
- [ ] The main-branch workflow runs the same jobs.
- [ ] The reason for `-fno-sanitize=vptr` is documented next to the preset, or the flag is removed.
- [ ] Both jobs are green on `main` after tasks 003 and 012 are fixed; suppression files, if any, are committed and commented.
