# 011 — No outgoing rate limiting and no flood-wait handling

- **Priority:** High
- **Category:** Reliability / Abuse protection / Telegram account safety

## Affected files & line numbers

- `lib/channel_tg/src/tg_channel.cpp:128-153` — `send()` forwards every command to TDLib.
- `lib/channel_tg/src/tg_channel.cpp:155-167` — `send_typing()` likewise.
- `lib/channel_tg/src/tg_channel.cpp:460-466` — one `viewMessages` request per accepted message.
- `lib/channel_tg/src/tg_channel.cpp:426-429` — TDLib errors, including 429 "Too Many Requests: retry after N", are only logged.
- `lib/brain/src/orchestrator.cpp:27-42` — one detached reply task per incoming message, no bound.
- `lib/core/include/core/error.hpp:18` — `channel_rate_limit` is defined and never used.
- `docs/PROJECT_CONTEXT.md:67` (decision 3), `docs/mvp_alpha1.md:63` — the specified limits.

## Problem

The design requires a per-chat token bucket (1 message per 3 s, burst 2), a process-wide ceiling of 20 messages per minute, and a bucket pause for the duration TDLib returns in a flood-wait error. None of it exists. Each accepted message produces three TDLib requests, and N incoming messages produce N replies within about three seconds.

## Risk

This is a userbot on a personal account. Bursts of automated replies are a known trigger for Telegram flood limits and account restrictions. Any allowed sender (or any sender at all while task 001 is open) can cause the burst deliberately.

## Acceptance Criteria

- [ ] A per-chat token bucket (1 msg / 3 s, burst 2) and a global limit (20 msg / min) gate `sendMessage`; values come from configuration with these defaults.
- [ ] A TDLib error with code 429 is parsed for its retry-after value; the affected bucket is paused for that duration, logged at `Warn` as in the `AGENTS.md` example, and the request is not retried in a loop.
- [ ] Commands rejected by the limiter are logged with `trace_id` and `core::ErrorCode::channel_rate_limit`; they are not silently dropped.
- [ ] The limiter takes an injected clock; unit tests cover burst, refill, global ceiling, and flood-wait pause without real sleeps.
