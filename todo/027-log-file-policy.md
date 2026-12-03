# 027 — Log file is truncated on start, unrotated, unflushed, and not configurable

- **Priority:** Medium
- **Category:** Observability

## Affected files & line numbers

- `lib/telemetry/src/logger.cpp:42` — `basic_file_sink_mt("smlq_sfw.log", true)`: fixed relative path, `truncate = true`.
- `lib/telemetry/src/logger.cpp:44-45` — patterns contain no thread id.
- `lib/telemetry/src/logger.cpp:50-51` — `flush_on(err)` only; no periodic flush.
- `lib/telemetry/include/telemetry/logger.hpp:15` — `Init` takes only an application name.
- `docs/ARCHITECTURE.md:126`, `docs/mvp_alpha1.md:52` — claim JSON structured logs.
- `lib/telemetry/tests/telemetry_test.cpp:7-78` — every test creates or truncates `smlq_sfw.log` in the test working directory.

## Problem

- Each start erases the previous run's log, including the evidence of the crash that caused the restart.
- The file is unbounded; at `TRACE` the receive loop writes several lines per TDLib update.
- Records below `Error` stay in the stdio buffer; after a crash the last lines — the ones that matter — are missing.
- The path depends on the working directory and cannot be changed or disabled (task 014).
- Without a thread id, interleaved records from pool threads and the receive thread cannot be attributed.
- The documented JSON format does not exist.

## Risk

The `AGENTS.md` goal "a bug is reproducible from the log alone" cannot be met for crashes and restarts; disk exhaustion on long-running debug sessions.

## Acceptance Criteria

- [ ] The log path comes from configuration (`LOG_FILE`, empty disables the file sink); `Logger::Init` receives it as a parameter.
- [ ] The file sink appends and rotates (`rotating_file_sink_mt` with configured size and count).
- [ ] Records are flushed at `Warn` and above and periodically (`spdlog::flush_every`), and on the fatal-exit paths of task 009.
- [ ] Patterns include the thread id.
- [ ] Either a JSON sink is implemented or the JSON claim is removed from the documents.
- [ ] Telemetry tests write to a temporary directory or use a null/ostream sink.
