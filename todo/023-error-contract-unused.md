# 023 — `core::Error` / `std::expected` contract exists but no code uses it

- **Priority:** Medium
- **Category:** Architecture / Conventions

## Affected files & line numbers

- `lib/core/include/core/error.hpp:11-50`, `lib/core/src/error.cpp:8-40` — `ErrorCode` and `Error`, referenced only by `lib/core/tests/core_test.cpp`.
- `lib/core/include/core/channel/ichannel.hpp:14-20` — `start`, `stop`, `send`, `send_typing` all return `Task<void>`.
- `lib/channel_tg/src/tg_channel.cpp:129-132` — unauthorised `send()` logs a `Warn` and reports success to the caller.
- `lib/channel_tg/src/tg_channel.cpp:156-158` — unauthorised `send_typing()` returns with no log at all.
- `lib/channel_tg/src/tg_channel.cpp:188-191` — a request dropped because the client is not started is a `Warn` only.
- `app/src/env.cpp:12-20` — parse failure is reported as a fallback value.
- `AGENTS.md:86-90` — the rule: return `std::expected<T, core::Error>`, use stable codes, log before returning.

## Problem

No function in `app/` or `lib/` returns `std::expected`, and no production code constructs a `core::Error`. Failures are expressed as log lines with free-text reasons, and callers always see success. The error model that Brain needs in Alpha 2 (fallback reply on `llm_timeout`, and so on) has no working precedent in the code base.

## Risk

Callers cannot react to failures; error handling will be invented ad hoc per feature; the documented convention and the code keep diverging.

## Acceptance Criteria

- [ ] `IChannel::send` and `send_typing` return `Task<std::expected<void, core::Error>>` (or failures are published as a typed error event — one mechanism, recorded in `docs/ARCHITECTURE.md`).
- [ ] "Not authorised", "client not started", validation failure, and rate-limit rejection each map to a distinct `core::ErrorCode` and are logged at `Error` with `trace_id` before being returned.
- [ ] The app-level command handlers in `app/src/app.cpp:72-84` log returned errors.
- [ ] `Error::trace_id` uses `core::TraceId`; the unused `<system_error>` include in `error.hpp:7` is removed.
- [ ] Unit tests assert the returned code for each failure path.
