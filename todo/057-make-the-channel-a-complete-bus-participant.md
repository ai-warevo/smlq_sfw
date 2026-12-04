# 057 — TgChannel is half a bus participant: `IChannel::send*` bypasses the bus and `app` owns the bridge

- **Priority:** Medium
- **Category:** Architecture / Lifecycle

## Affected files & line numbers

- `lib/core/include/core/channel/ichannel.hpp:21,23` — `send` / `send_typing`: direct virtual commands that duplicate `SendMessageCommand` / `SendTypingCommand` (`events.hpp:15-18,27-30`).
- `app/src/app.cpp:149,156-167` — the composition root subscribes to both commands and forwards each one to `channel->send*`; the `subs` vector is a local that outlives `channel->stop()` (`:206`) and is destroyed only on return.
- `lib/channel_tg/src/tg_channel.cpp:298-326` — `stop()` joins the threads and drains the bus but never unsubscribes anything, because the channel has nothing to unsubscribe.
- `lib/channel_tg/src/tg_channel.cpp:329,357,1046` — the send guard is `is_authorized_`, which `stop()` does not reset; a command delivered during shutdown passes the guard and reaches a client whose receive loop is gone.
- `lib/channel_tg/include/channel_tg/tg_channel.hpp:14` — the doc comment says the channel "subscribes to SendMessageCommand"; the subscription lives in `app`.
- `lib/channel_tg/tests/test_tg_channel.cpp:250,548-549,563,581,594` — outbound tests call `channel->send*` directly.
- `app/tests/app_test.cpp:77-130` — `FakeChannel` implements `send` / `send_typing` to count calls.

## Problem

`TgChannel` publishes `MessageReceivedEvent` and `ChannelErrorEvent` but does not consume its own commands. Every other domain reaches the channel only through the bus; the composition root is the one component with a direct `IChannel` pointer, and it has to know which event maps to which method. Any second consumer of `IChannel` (a Discord channel, a retry queue, a test) can send without publishing, so the bus is no longer the single audit point for outbound traffic, and a process split would move `channel_tg` to another node while the bridge stays in `app` — the one edge a network transport cannot carry.

The same asymmetry is a shutdown hole: the bridge subscriptions are owned by `app` and cancelled after `channel->stop()` has already joined the receive thread, so a `SendMessageCommand` published by a Brain task that finished late is forwarded to `TgChannel::send`, passes `is_authorized_`, and is queued on a TDLib client nobody reads any more (see [017](017-shutdown-order-loses-pending-sends.md)).

## Risk

- Outbound traffic has two paths; metrics and ordering rules (022, 024) must be enforced twice or one path goes unobserved.
- Commands accepted during shutdown are silently lost or left in "sending" state.
- The dependency rule "domains talk through the bus" is false for the one domain that actually sends.

## Target design

- `core::channel::IChannel` is lifecycle-only: `start()` and `stop()`.
- `TgChannel::start()` subscribes to `SendMessageCommand` and `SendTypingCommand` on its bus and stores both `aw::tobus::Subscription` handles; the handlers call the private `send` / `send_typing` logic that exists today.
- `TgChannel::stop()` cancels both subscriptions **before** joining the threads and before `co_await bus_->drain()`, so handlers already inside a send finish before the client is torn down, and nothing new is delivered afterwards.
- `app/src/app.cpp` keeps the `ChannelErrorEvent` subscription and the lifecycle wiring only; the `subs` vector shrinks to one handle.

## Acceptance Criteria

- [ ] `IChannel` exposes `start()` and `stop()` only; no `send*` declaration remains in `lib/core/`.
- [ ] `TgChannel` subscribes to `SendMessageCommand` and `SendTypingCommand` in `start()` and cancels both subscriptions at the top of `stop()`; the handlers run the existing `send` / `send_typing` code.
- [ ] `app/src/app.cpp` has no `channel->send*` call and subscribes to `ChannelErrorEvent` only.
- [ ] `channel_tg` outbound tests publish the command and assert on `FakeTdClient` after `bus->drain()`; `app_test.cpp`'s `FakeChannel` subscribes to both commands and counts through the bus.
- [ ] A `channel_tg` test publishes `SendMessageCommand` after `stop()` began and asserts the TDLib client received no `sendMessage`.
- [ ] The doc comment in `tg_channel.hpp` and Event Flow step 4 in `docs/ARCHITECTURE.md` describe the new flow; the two items this fixes in [039](039-docs-architecture-drift.md) (`tg_channel.hpp:13`, "TgChannel subscribes to commands") are struck there.
- [ ] `make gate PRESET=clang-22-libcxx-debug`, `make test PRESET=gcc-15-debug`, `make asan && make tsan` pass (shutdown order changes).
