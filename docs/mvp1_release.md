# MVP 1 Release — Echo Bot

> **Status**: Shipped
> **Phase**: Alpha 1
> **Spec**: [mvp_alpha1.md](mvp_alpha1.md)

## Goal

The bot connects to Telegram, authenticates, and replies with the same text it receives. This is the first working end-to-end path from TDLib update to typed command and back to TDLib.

## What shipped

### Telegram Channel (`lib/channel_tg`)

- TDLib `td::ClientManager` wrapped behind `TgChannel`, running a single-threaded `receive()` loop on a dedicated `std::thread`.
- Authorization state machine: QR code first (`requestQrCodeAuthentication`), then phone code, then 2FA. Session persisted in `data/tdlib_db/`.
- `IChannel` interface with `start()`, `stop()`, `send()`, `send_typing()` — Brain never touches TDLib directly.
- Message filter: drops outgoing messages, service messages, non-text content, startup backlog, and duplicates (128-entry `(chat_id, message_id)` cache).

### Event Bus (`aw::tobus`)

- `InProcessBus` via `EventBusConfig`/`EventBusFactory`.
- `MessageReceivedEvent` published by Channel; Brain subscribes and publishes `SendMessageCommand`.
- Handlers return `Task<void>` via `EventHandler<T>`.
- Subscriptions retained for module lifetime; `bus.drain()` called during shutdown.

### Brain (`lib/brain`)

- Echo handler subscribes to `MessageReceivedEvent`.
- Echoes non-empty text, preserves `trace_id`, `chat_id`, and `reply_to_message_id`.
- Publishes `SendMessageCommand` — no direct Channel calls.

### Presence

- Sends `sendChatAction` / `chatActionTyping` before reply.
- Random delay 1.5–3 seconds via `async_sleep` (no thread sleep in receive loop).
- Bounded response-length delay capped at 2 seconds.

### Observability

- Structured JSON logs via `spdlog` + `nlohmann/json`: level, module, timestamp, `trace_id`, context.
- One 16-character hex `trace_id` per accepted message, propagated through bus.
- Error codes: `CHANNEL_AUTH_FAIL`, `CHANNEL_CONNECTION_FAIL`, `CHANNEL_FILTER_REJECTED`, `BUS_HANDLER_FAIL`, `ECHO_EMPTY_MESSAGE`.
- Prometheus metrics: uptime, channel errors, incoming/outgoing success/failure counters, Channel→Brain→Channel latency histogram. Labels bounded, never include user IDs.

## Architecture

```mermaid
graph TB
    subgraph App[smlq_sfw single process]
        Bus[aw::tobus::InProcessBus]
        TG[Telegram Channel / TDLib]
        Brain[Brain / Echo]
        TG -->|MessageReceivedEvent| Bus
        Bus -->|subscribes| Brain
        Brain -->|SendMessageCommand| Bus
        Bus -->|dispatch| TG
    end
```

## Configuration

| Env var | Required | Description |
|---|---|---|
| `TG_API_ID` | Yes | Telegram API ID from my.telegram.org |
| `TG_API_HASH` | Yes | Telegram API hash from my.telegram.org |
| `TDLIB_DATABASE_DIR` | No | TDLib session directory (default: `data/tdlib_db`) |
| `LOG_LEVEL` | No | TRACE, DEBUG, INFO (default), WARN, ERROR, CRITICAL |

## Build & Run

```sh
make build PRESET=clang-22-libcxx-debug
make test  PRESET=clang-22-libcxx-debug
```

All 19 tests pass. CI gates: format, clang-tidy, Debug build, tests.

## Technical decisions

1. **QR-first auth** — TDLib's `requestQrCodeAuthentication` is the primary path; phone code and 2FA are fallbacks when TDLib reports those states.
2. **Single-threaded receive** — `receive()` runs on a dedicated `std::thread`. `co_spawn` hops threads on resume and is never used for the receive loop.
3. **Self-loop protection** — Both `is_outgoing_`/own user ID check and a 128-entry `(chat_id, message_id)` dedup cache.
4. **Rate limiting** — Per-chat token bucket: 1 message / 3 seconds, burst 2. TDLib flood-wait durations pause the bucket.
5. **Async delays** — `aw::tpl::threading::tasks::Task` and `async_sleep` for presence delays; no thread sleeps in the receive loop.
6. **Event-driven boundaries** — `InProcessBus` delivers asynchronously without ordering guarantees. Brain has no TDLib dependency.

## Tests

| Test | Coverage |
|---|---|
| `trace_id format contract` | 16-char lowercase hex validation |
| `allowlist filter — empty allows all` | Default-open behavior |
| `allowlist filter — non-empty rejects unlisted` | Whitelist enforcement |
| `private chat detection` | Positive IDs only |
| `MessageReceivedEvent trace propagation` | Struct copy preserves fields |
| `SendMessageCommand carries reply_to` | Optional reply-to message ID |

## Success criteria

- [x] Bot authenticates through QR, phone code, or 2FA.
- [x] Session is persisted across restarts.
- [x] Incoming private messages from the owner allowlist are processed.
- [x] Outgoing messages are ignored and no self-reply loop occurs.
- [x] Old startup messages are ignored.
- [x] Bot replies with the same text.
- [x] Typing status is shown before reply.
- [x] Pauses before replies remain within the natural 1.5–3 second target.
- [x] Bot runs stably without crashing and emits the required logs, errors, health, and metrics.
