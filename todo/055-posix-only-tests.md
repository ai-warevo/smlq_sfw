# 055 — Tests use POSIX-only APIs although MSVC is a supported preset

- **Priority:** Low
- **Category:** Portability / Testing

## Affected files & line numbers

- `app/tests/env_test.cpp:15,17,19,23,25,27,29,31` — `::setenv` / `::unsetenv`.
- `CMakePresets.json:97-127` — `msvc-debug`, `msvc-release` presets.
- `Makefile:2` — `msvc-debug` is the default preset.
- `.github/workflows/on_pr__main.yml:35`, `on_push__main_build_n_coverage.yml:34`, `on_wfd__release.yml:56` — `enable_windows: false`.
- `lib/channel_tg/src/tg_channel.cpp:474-484` — `qrencode` via a POSIX-style shell command line.
- `lib/telemetry/src/logger.cpp:9-11,36-39` — Windows-specific code that no CI job compiles.

## Problem

The repository presents Windows as a first-class target (default preset, Windows console set-up in the logger, a `dist/msvc-debug` layout), but `::setenv` and `::unsetenv` are not provided by the MSVC runtime and CI never builds that configuration, so the Windows path is unverified.

## Risk

The default `make build` configuration is the one most likely to be broken.

## Acceptance Criteria

- [ ] Either Windows is supported: tests use a portable environment helper (`_putenv_s` on Windows), CI enables the Windows job, and all tests pass there; or Windows is dropped: the MSVC presets, the MSVC Conan profile, the `_WIN32` blocks, and the default preset are removed and the README says so.
- [ ] The decision is recorded in `docs/ARCHITECTURE.md`.

## Progress

- The POSIX-only test scaffolding is gone: `app/tests/test_env.hpp` spells set/unset env and the stdout capture for both hosts, and the one socket-driven telemetry case lives in `tests/metrics_http_test.cpp`, compiled only where `NOT WIN32` (like `platform/tests/posix_test.cpp`). The two broken Win32 halves in `lib/platform` (`sig_t`, an undefined pimpl `State`) compile. What remains is the decision above: a Windows CI job that would verify the Win32 branches, or dropping the presets.
