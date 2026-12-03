# 048 — Version is not compiled into the binary; version records disagree

- **Priority:** Low
- **Category:** Release hygiene / Observability

## Affected files & line numbers

- `CMakeLists.txt:3-7` — `VERSION` is read into `PROJECT_VERSION` and used nowhere else.
- `app/src/app.cpp:43` — the start-up record has no version.
- `app/src/app.cpp:36` — `argc`/`argv` are ignored; there is no `--version`.
- `lib/channel_tg/src/tg_channel.cpp:208-210` — TDLib is told `application_version_ = "1.0"`, `device_model_ = "Desktop"`, `system_language_code_ = "en"`.
- `VERSION:1` — `0.0.7`.
- `CHANGELOG.md:8-12` — a single entry, "Maintenance release".
- Git history — commit `8bb2f8b` is titled "prepare release 0.1.0".
- `.github/workflows/on_wfd__release.yml:6-10,58` — a manual version override can release a number that differs from `VERSION`.

## Problem

A log file or a running process cannot be mapped to a source revision. The Telegram session list shows the bot as "Desktop 1.0" whatever is deployed. The version file, the changelog, and the commit history name three different states.

## Risk

Bug reports cannot be tied to a build; release notes do not describe changes.

## Acceptance Criteria

- [ ] CMake generates a version header (version and git revision) and the start-up `Info` record includes both.
- [ ] `smlq_sfw --version` prints the version with `fmt::print` and exits 0.
- [ ] `application_version_` uses the generated version.
- [ ] `VERSION`, `CHANGELOG.md`, and release tags are consistent; the release workflow rejects an override that differs from `VERSION`, or writes it back.
