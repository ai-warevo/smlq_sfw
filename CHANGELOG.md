<!-- AUTO-GENERATED — DO NOT EDIT MANUALLY. Updated by the GitHub Actions release pipeline. -->

# Changelog

All notable changes to this project will be documented in this file.

The format is based on [Keep a Changelog](https://keepachangelog.com),
and this project adheres to [Semantic Versioning](https://semver.org).

## [1.0.0] - 2026-12-05

### Breaking

- replace `.env` with `config.json`

### Added

- limit sendMessage per chat and log limiter drops
- connect through a Telegram proxy from a share link
- tolerate connect blips with telegram.connect_attempts windows
- fail loudly when Telegram is unreachable; expose connected health
- implement run_command on Win32 so the QR login renders there
- `--version` / `-v` and `--help` / `-h`: print the version and configure-time build metadata (build type, compiler, OS/arch) or the usage, and exit `0` without touching `config.json` or the logger
- CI starts the installed binary in every preset: the CTest case `smlq_sfw_version_smoke`, `make smoke` after `make test`, and `smlq_sfw --version` in `Dockerfile.prod`
- make app run graph testable
- expose /metrics and /health endpoints with Prometheus metrics
- Health state and Prometheus metrics (`/health`, `/metrics` on `metrics_bind`); Compose and `Dockerfile.prod` health checks fail while the channel is not authorized
- enforce per-sender and global rate limits
- `telegram.proxy`: connect through an MTProto or SOCKS5 proxy given as a Telegram share link (`tg://proxy?…`, `tg://socks?…`, or the same under `https://t.me/`). The link is the single source of truth: with none, the channel disables the proxy TDLib remembered from an earlier start

### Changed

- move every OS-specific block into lib/platform
- inject the echo delay, sleeper, clocks and trace-id source
- make the channel a complete bus participant
- run the Fable 5.2 audit
- drop test hooks, keep TDLib private to the adapter
- wrap td::ClientManager behind the ITdClient seam

### Fixed

- wait for echo completion before stopping test orchestrator
- track requests by query id; trace send outcomes
- log TDLib connection state changes
- fail start when the tdlib directory cannot be created; CI builds Windows
- make the Win32 signal and terminal_echo halves compile
- make the signal flag a lock-free atomic so TSan sees the handoff
- ask again for a rejected code or password, fail dead ends
- make start()/stop() a single-shot lifecycle state machine
- move auth prompts off the TDLib receive thread
- Missing or invalid credentials are not rejected at startup
- start qrencode without a shell and validate the QR login link
- make signal handling async-signal-safe
- make logging after Logger::Shutdown a no-op
- return distinct exit codes and catch all startup exceptions
- prevent use-after-free by draining TaskGroup in Orchestrator::stop
- make sender allowlist fail closed

## [0.0.9] - 2026-12-03

### Changed

- Maintenance release

## [0.0.8] - 2026-12-02

### Changed

- Maintenance release