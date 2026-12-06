<!-- AUTO-GENERATED — DO NOT EDIT MANUALLY. Updated by the GitHub Actions release pipeline. -->

# Changelog

All notable changes to this project will be documented in this file.

The format is based on [Keep a Changelog](https://keepachangelog.com),
and this project adheres to [Semantic Versioning](https://semver.org).

## [1.2.0] - 2026-12-06

### Added

- [79feb79](https://github.com/ai-warevo/smlq_sfw/commit/79feb7906501d02004513d533fb31e3f38675dac) compile the version and git revision into the binary

### Changed

- [4c3d060](https://github.com/ai-warevo/smlq_sfw/commit/4c3d060d0f378e43b103c0024900250b35cf7c4c) drop the unused ZLIB find_package, the ignored argc and the stale git rules
- [fad53cb](https://github.com/ai-warevo/smlq_sfw/commit/fad53cbf496d963d2207f3e4599d94e6edb55aa2) the logger formats with fmt, and a log call never throws
- [dd3cb7e](https://github.com/ai-warevo/smlq_sfw/commit/dd3cb7e918a65b3131430eb6f638738dceffef99) remove the placeholder modules and their commented-out contracts

### Fixed

- [dd488a7](https://github.com/ai-warevo/smlq_sfw/commit/dd488a74a99a7a00e2bbfb9b5f39f8599206ef35) cut the startup backlog boundary from Telegram's clock, not the host's

## [1.1.0] - 2026-12-06

### Added

- [29f78d6](https://github.com/ai-warevo/smlq_sfw/commit/29f78d6d4eea3550dac3a7010ce52fc545a3828f) compiler warnings on every target, errors in CI
- [8c86ccb](https://github.com/ai-warevo/smlq_sfw/commit/8c86ccbf6f7f2819432cae36c762728957fed7a5) rotating, appended log file from config, flushed and thread-tagged
- [aeb6de8](https://github.com/ai-warevo/smlq_sfw/commit/aeb6de8bad6e6f8a4fa7da5a4ce26fc16f204c78) log in by phone code when telegram.phone is set
- [92f88c1](https://github.com/ai-warevo/smlq_sfw/commit/92f88c15e7794417e9e6a214e102e152d1618c4b) order a handler's work per chat and bound it process-wide
- [474856b](https://github.com/ai-warevo/smlq_sfw/commit/474856b76079a009a174a666ae60f5a0c2ed9876) keep the TDLib session owner-only and optionally encrypted
- [0552cc9](https://github.com/ai-warevo/smlq_sfw/commit/0552cc9a6df273a69737ee99d74194a571867bf2) render the QR login in-process, so it works on Windows

### Changed

- [d057fa6](https://github.com/ai-warevo/smlq_sfw/commit/d057fa67612320372ded68569656ead5fa5665e7) one trace-id source in core; AGENTS.md stops calling the id aliases strong
- [3595ca5](https://github.com/ai-warevo/smlq_sfw/commit/3595ca5e3920c0dbfcec45024823b51598189546) carry the multi-step recipes in scripts/*.py, keep Make thin
- [c905e14](https://github.com/ai-warevo/smlq_sfw/commit/c905e149fc5e5a7eac0a7e561e7dbbff7229dc54) keep only the settings Alpha 1 reads and reject unknown keys by name
- [6f72606](https://github.com/ai-warevo/smlq_sfw/commit/6f726062d7285a02d454adb9273d1d8314e9bf53) a feature is a Handler<T>; the orchestrator owns only the lifetime
- [d059658](https://github.com/ai-warevo/smlq_sfw/commit/d059658aa96e1995e4a4cdacdbf9883e44581012) split the bus vocabulary by kind and enforce trace_id first
- [daac921](https://github.com/ai-warevo/smlq_sfw/commit/daac921263af15267aa1277d8bc5a9c93a698bdf) make the message discriminators enums before media lands
- [a34324f](https://github.com/ai-warevo/smlq_sfw/commit/a34324f2a28472ad2ae7374a8146ad34a0d2592b) split the CLI bootstrap from the host-agnostic runtime
- [6ece8f6](https://github.com/ai-warevo/smlq_sfw/commit/6ece8f685eae6f6e0309c0753a2e9626d3c7da31) add create_orchestrator so the composition root stops wiring the domain
- [21bc39d](https://github.com/ai-warevo/smlq_sfw/commit/21bc39d08416a9f6e2957a8aa5f64e3683481162) group lib/ into core, shared, infra and domains layers
- [b56d09a](https://github.com/ai-warevo/smlq_sfw/commit/b56d09a1c4ec617d4ea0f3323bcedc2ac5fa9d0a) move the QR encoder into its own leaf domain

### Fixed

- [79de87d](https://github.com/ai-warevo/smlq_sfw/commit/79de87dd413bdd78a94ccb82d3e359d2fcba2d2c) chat and sender types come from TDLib, not the id's sign
- [9c3259f](https://github.com/ai-warevo/smlq_sfw/commit/9c3259f337c0161b45634ecef3f393a5f069aebe) default PRESET follows the host; stop Conan writing a root CMakeUserPresets.json
- [fb916d2](https://github.com/ai-warevo/smlq_sfw/commit/fb916d2031ef8feb711c689e08425868b5ef667c) set received_at from TDLib's date, drop IncomingMessage fields no producer sets
- [d72f4bb](https://github.com/ai-warevo/smlq_sfw/commit/d72f4bbd2660d3d29250de3825b5fc4047600659) give the dev image the tools the documented workflow needs
- [a0c7432](https://github.com/ai-warevo/smlq_sfw/commit/a0c743285b696a3891161fafbdfd8bc706dc399f) decouple the bot from the LLM server, split CPU/GPU, pin every image
- [06dd576](https://github.com/ai-warevo/smlq_sfw/commit/06dd576ef55b4be3322defa1031aa3b1f1ebb8c9) give every outbound refusal a stable code and its trace
- [dffa402](https://github.com/ai-warevo/smlq_sfw/commit/dffa402f43d9d0ef3506a595f9b817acd1e42822) validate outgoing text at the send boundary and split long replies
- [41f31b2](https://github.com/ai-warevo/smlq_sfw/commit/41f31b2a6923580eb5cb338382b98b21b9f3f8d2) follow updateUser for the contact allowlist and rebuild it on re-authorisation
- [bc61207](https://github.com/ai-warevo/smlq_sfw/commit/bc61207ed58eef4716f7954f4d9851604c2081e7) evict the dedup cache by insertion order with a ten-minute TTL
- [07d4ade](https://github.com/ai-warevo/smlq_sfw/commit/07d4ade5acfefb6f4db5b41c5731543a508b3e3b) make the receive loop its own exception boundary
- [2a40aed](https://github.com/ai-warevo/smlq_sfw/commit/2a40aeddce3b19e8911de70f861798f1f248bb5f) shut down in order: stop accepting, drain at the root, close TDLib explicitly
- [45a80e3](https://github.com/ai-warevo/smlq_sfw/commit/45a80e331fd278a50a724d0bda14139cd1344d1b) check trace_id first only where offsetof is defined, so MSVC Debug compiles
- [47abed9](https://github.com/ai-warevo/smlq_sfw/commit/47abed91197429a9fe7c1fb5edfd313707db44a9) parse log_level once, case-insensitively, with no silent fallback
- [9417a07](https://github.com/ai-warevo/smlq_sfw/commit/9417a071f9332e3d97caefc141cbd7378ce4d468) stop writing the QR login link to the log
- [0a176f3](https://github.com/ai-warevo/smlq_sfw/commit/0a176f3ae76234fd3ef9c3b6fb87edc2346bec60) make the prod image run under compose and keep the logger from killing start-up
- [ed8e002](https://github.com/ai-warevo/smlq_sfw/commit/ed8e00206120ac2c8dc4fde54749f352159d688c) inject the trace-id source and cover concurrent echo and trace-id generation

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