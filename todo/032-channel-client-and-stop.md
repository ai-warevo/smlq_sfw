# 032 — channel_tg: the client and the stop are one synchronized state

**Status: decided, not implemented.** Depends on 031.

## Why

`client_` is a plain `shared_ptr` read by bus-pool deliveries (`send_tracked_request`) while `stop()` and the destructor `reset()` it; the file's comment justifies that with "the subscriptions are all gone first", but a `Subscription` reset only stops new deliveries — one already running is neither awaited nor interrupted. `stop()` also marks the channel `stopped` and notifies before it publishes `ChannelStoppedEvent`, so a second concurrent `stop()` can return while the first still uses `this`. Alongside these: an outcome update with a null message leaks its `InflightSends` entry, the dedup cache is written before the publish it guards, `retry after` is uncapped, the terminal event's trace is always empty, a TDLib close racing a voluntary stop can report a terminal failure, and the per-sender limiter never prunes a removed contact.

## Acceptance Criteria

1. `client_` becomes `std::atomic<std::shared_ptr<ITdClient>>` (or the same mutex guards read and reset); `send_tracked_request` and `shutdown_step` load one local, `send()` drops through the existing unauthorized path when `closing_` or the local is null, and reset happens under the same guard after the joins. A TSan test races a deliberately delayed delivery against `stop()`.
2. `stop()` publishes `ChannelStoppedEvent` and finishes its teardown logging before `set_lifecycle(stopped)` notifies; a two-concurrent-stop test proves the second waits for the whole teardown and a destroy after either return is safe.
3. `InflightSends` gains a take-by-provisional-id lookup, and `handle_send_outcome` uses it when the outcome update carries no message (today the entry stays forever and a later `stop()` waits its first budget); test.
4. `seen_.record` runs after a successful `publish`; a refusing bus leaves the message answerable; test through the fixture's refusing bus.
5. `parse_retry_after` clamps the pause to 1 hour with a Warn; a `retry after 2147483647` test proves outbound traffic is not blocked for years.
6. The terminal `ChannelErrorEvent` is stamped with a fresh trace id from `trace_id_fn_`; the test asserts `core::is_trace_id`.
7. A dedicated "voluntary shutdown" atomic (set by the first shutdown step) separates "TDLib closed on its own" from "stop() closed it": a close racing `stop()` publishes no terminal event, so a SIGTERM shutdown still exits 0; test.
8. `SenderLimiter` prunes buckets for senders no longer on the rebuilt allowlist (the husband stays); test.
9. `make local-gate PRESET=clang-22-libcxx-debug` → `GATE PASSED`; `make asan && make tsan`.
10. One commit: `fix(channel_tg): the client and the stop are one synchronized state`, deleting this task file.

## Files

1. `lib/domains/channel_tg/src/channel/tg_channel_impl.hpp`, `src/channel/tg_channel.cpp`, `src/channel/tg_channel_traffic.cpp`, `src/channel/tg_channel_auth.cpp`, `src/requests/inflight_sends.hpp`, `src/limits/outbound_limiter.cpp`, `src/limits/sender_limiter.hpp`, `src/limits/sender_limiter.cpp`.
2. `lib/domains/channel_tg/tests/test_lifecycle.cpp`, `tests/test_connection.cpp`, `tests/test_ratelimit.cpp`, `tests/test_inbound_filter.cpp`, `tests/test_auth.cpp`, `tests/channel_fixture.hpp`, `tests/testing.hpp`.

## Out of scope

Bounding the roster maps (documented: they mirror what TDLib named); a watchdog around the unbounded joins on injected seams.
