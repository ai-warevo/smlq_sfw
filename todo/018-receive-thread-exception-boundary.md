# 018 — The TDLib receive thread has no exception boundary

- **Priority:** Medium
- **Category:** Reliability / Crash

## Affected files & line numbers

- `lib/channel_tg/src/tg_channel.cpp:93-108` — the thread body calls the dispatchers with no `try`/`catch`.
- `lib/channel_tg/src/tg_channel.cpp:468` — `bus_->publish(evt)` can throw (`std::logic_error` on an event-id collision, `std::bad_alloc`).
- `lib/channel_tg/src/tg_channel.cpp:444-458` — string and event construction can throw `std::bad_alloc`.
- `lib/telemetry/include/telemetry/logger.hpp:24-28` — `std::format` inside every log call can throw.

## Problem

Any exception that escapes `handle_update_impl` or `handle_query_response` leaves the thread function and calls `std::terminate`. One malformed update or one failed allocation takes the whole process down without a log record.

## Risk

Process abort without flush or TDLib close; the triggering update is unknown because nothing was logged.

## Acceptance Criteria

- [ ] Each loop iteration is wrapped: `std::exception` and unknown exceptions are logged at `Error` with the update type id and `core::ErrorCode::bus_publish_fail` or a channel code, and the loop continues.
- [ ] Repeated failures (configurable threshold) escalate to a terminal channel state (task 008) instead of spinning.
- [ ] A unit test injects a bus whose `publish` throws and asserts that the next update is still processed.
