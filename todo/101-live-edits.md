# 101 — core,channel_tg: a reply is edited in place under its own budget

**Status: decided, not implemented.**

## Why

A streamed reply must appear as one growing message, not one message per chunk, and Telegram limits edits just like
sends. [MVP Live replies](mvp_live_replies.md) § Provisional edits adds `EditMessageCommand` and one edit bucket in
the channel, resolved through the provisional-send trace the channel already remembers.

## Acceptance Criteria

1. `EditMessageCommand{trace_id, chat_id, text}` is declared in `lib/core/include/core/events/messaging.hpp` with
   `TraceId` first; the channel is its one executor; an edit of an empty text or an over-4096-unit text is refused
   whole with one `Error`, never split.
2. The channel resolves the provisional message by the trace id of the send the edit extends — the
   `inflight_sends_` provisional table it already keeps — and a trace it does not know is a refusal with a named
   reason, never a blind edit of the wrong message.
3. `editMessageText` is dispatched through the existing request table with its own `RequestKind`; the channel applies
   `telegram.edit_rate` (burst 1, refill 1/1.5 per s) plus the global outbound ceiling and the 429 pause, and reports
   a refused edit with one `Warn` and no retry.
4. `telegram.edit_rate` arrives by the procedure in [CONFIGURATION § Adding a setting](../docs/CONFIGURATION.md) with
   its example, doc row and `config_test` default; both `burst` and `refill_per_sec` are required and positive.
5. `reply_edits_total{status}` is served on `/metrics` with an enum status; `EDIT_FAILED` exists in
   `core/error.hpp`/`error.cpp`; no edited text is logged.
6. `lib/domains/channel_tg/tests/` pins: an edit reaches the right provisional message, an unknown trace is refused,
   the bucket's rate, the 429 pause and no retry, and an empty/over-long edit dropped whole.
7. `make test PRESET=gcc-15-debug` passes; `make asan && make tsan` passes.
8. `make local-gate PRESET=clang-22-libcxx-debug` → `GATE PASSED`.
9. One commit: `feat(core,channel_tg): a reply is edited in place under its own budget`, deleting this task file.

## Files

1. `lib/core/include/core/events/messaging.hpp`.
2. `lib/domains/channel_tg/src/channel/` (the edit dispatch), `src/requests/request_tracker.hpp`,
   `src/limits/outbound_limiter.*` if the edit bucket reuses it, `src/outbound/` (the edit text rules).
3. `lib/core/include/core/config/telegram.hpp`, `lib/core/src/config/telegram.cpp`, `config.json.example`,
   `lib/core/tests/config_test.cpp`.
4. `lib/core/include/core/telemetry/itelemetry.hpp`, `lib/infra/telemetry/src/metrics.cpp`;
   `lib/core/include/core/error.hpp`, `lib/core/src/error.cpp`.
5. `lib/domains/channel_tg/tests/`, `docs/CONFIGURATION.md`, `docs/ARCHITECTURE.md`, `docs/RUNTIME.md`.

## Dependencies

- After 100.

## Out of scope

- The provisional publish timing and the final edit — task 102.
- Management edits of other messages: those are `IChannelManagement` and arrive with the Messages phase.
