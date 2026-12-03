# 004 — Any log call after `Logger::Shutdown()` dereferences a null logger

- **Priority:** High
- **Category:** Reliability / Crash

## Affected files & line numbers

- `lib/telemetry/src/logger.cpp:56-58` — `Shutdown()` calls `spdlog::shutdown()`.
- `lib/telemetry/src/logger.cpp:64-66` — `ShouldLog()` calls `spdlog::should_log()`.
- `lib/telemetry/src/logger.cpp:68-71` — `LogImpl()` calls `spdlog::default_logger_raw()->log(...)`.
- `lib/telemetry/include/telemetry/logger.hpp:24-28` — every `Trace/Debug/Info/Warn/Error/Critical` goes through `ShouldLog()`.
- `app/src/app.cpp:119` — `Shutdown()` runs while `brain`, `subs`, `channel`, and `bus` are still alive and the signal handler (`:27-30`) is still installed.
- `lib/channel_tg/src/tg_channel.cpp:65-72` — the destructor logs.

Evidence in dependencies (spdlog 1.17.0, `details/registry-inl.h:192-211`, `spdlog-inl.h:42-44`): `registry::shutdown()` calls `drop_all()`, which resets `default_logger_`; `spdlog::should_log()` is `default_logger_raw()->should_log(level)` with no null check.

## Problem

After `Logger::Shutdown()`, the first `tel::*` call from any thread is a null-pointer dereference. Reachable paths today:

- A second SIGINT/SIGTERM while `~TgChannel` waits for TDLib to close: `on_signal` calls `tel::Info`.
- A pool task that resumes late (task 003) or a bus handler still running.
- `~TgChannel` when `stop()` was not called before destruction.

## Risk

Segmentation fault during shutdown, at the moment TDLib is flushing its session database. An impatient operator pressing Ctrl+C twice triggers it.

## Acceptance Criteria

- [ ] `tel::*` calls made after `Logger::Shutdown()` (and before `Logger::Init()`) are safe: they are dropped or written to stderr, never a crash.
- [ ] `telemetry_test.cpp` contains a test that calls `Init`, `Shutdown`, then each log level, and passes under ASan/UBSan.
- [ ] In `app::run`, `Logger::Shutdown()` is the last action, after every domain object is destroyed and signal handlers are restored to their defaults.
