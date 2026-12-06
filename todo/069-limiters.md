# 069 — Move the limiters out: OutboundLimiter and SenderLimiter

## Context

Two rate limiters live inside `TgChannel`, both classic token buckets on the injected steady clock:

- the outbound one — `allow_outbound()` applies the flood-wait pause first (it costs no token), then the chat's `message_rate` bucket, then the process-wide `outbound_rate` bucket; `pause_outbound()` turns a TDLib 429 into an account-wide deadline that is only ever extended, with `parse_retry_after` falling back to 30 s; the chat buckets are bounded to 1,024;
- the inbound one — `allow_sender()` picks the husband's bucket or a contact's bucket by `config_.husband_user_id` and applies it before any side effect (no read receipt, no bus event, no reply).

Both are guarded by `limit_mutex_` because the outbound side is reached from the bus pool and the receive thread, and the inbound side runs on the receive thread. The algorithms are pure given a clock; the log lines (`… dropped trace_id=… (chat quota, N ms left)` and `rate limit — dropped message sender_uid=…`) stay in the channel.

## Scope

Extract to `lib/domains/channel_tg/src/`:
- `outbound_limiter.{hpp,cpp}` — `struct Refusal { gate, wait }`, `OutboundLimiter(config, clock)` with `allow(std::optional<ChatId>) -> std::optional<Refusal>` and `pause_for(const std::string& tdlib_message)`; `parse_retry_after` becomes its private helper. The lock is inside the unit, as `limit_mutex_` is today.
- `sender_limiter.{hpp,cpp}` — `SenderLimiter(config, clock)` with `allow(UserId) -> std::optional<std::chrono::milliseconds>` (the wait, or empty when a token was taken) and a pure `tier_for(UserId) -> const core::RateLimit&` selecting the husband tier only when `husband_user_id != 0` and the sender matches.

The limiter units take the clock through the constructor (`steady_clock_fn`), as the channel does today, and log nothing. The channel logs the existing `Warn` lines and counts the metric.

## Acceptance Criteria

- [ ] The two pairs exist under `src/`, each with a hand-written include guard and a one-line responsibility comment.
- [ ] `tg_channel.cpp` no longer defines `allow_outbound`, `pause_outbound`, `allow_sender`, `chat_limit`, `parse_retry_after`, `Refusal` or the four bucket members; the log lines `sendMessage dropped … (chat quota …)`, `(global ceiling …)`, `(flood-wait cooldown …)` and `rate limit — dropped message` are byte-identical to before the change.
- [ ] A new `tests/test_limiters.cpp` pins RULE-RATE-01…07 with unit cases: the gate order (a flood wait refuses before any bucket, and costs no token; a chat over its own quota costs the global bucket nothing), the 429 pause (extend-only, the 30 s fallback when the number is missing, the `retry after N` parse), the per-chat and global buckets' burst and refill, the husband/contact tier selection including `husband_user_id = 0`, and the 1,024 bound of the chat map; each case is tagged with its rule ID.
- [ ] The limiter units have no TDLib, bus, telemetry or logger dependency; time comes only from the injected clock.
- [ ] The 79 integration cases are unchanged and pass.
- [ ] `lib/domains/channel_tg/CMakeLists.txt` lists the new sources with the dependency boundaries intact.
- [ ] `make quick DOMAIN=channel_tg PRESET=clang-22-libcxx-debug` passes.
- [ ] `make gate PRESET=clang-22-libcxx-debug` passes.
- [ ] A mutex is moved and the limiters run on several threads: `make asan PRESET=gcc-15-asan` and `make tsan PRESET=gcc-15-tsan` are run and their results recorded; a host-caused failure is reported, not treated as a pass.
- [ ] CMake and `.cpp` changed: `make test PRESET=gcc-15-debug` passes.

## Dependencies

- After 068.

## Deliverable

`OutboundLimiter` and `SenderLimiter` as private units with their own lock and clock, their unit tests, and `TgChannel` using them.
