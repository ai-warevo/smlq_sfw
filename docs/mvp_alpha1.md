# MVP Alpha 1 — Auth + Echo Bot

## Goal

The bot connects to Telegram, authenticates, and replies with the same text it receives. This is the first working end-to-end path from TDLib update to typed command and back to TDLib.

## Scope

- Direct messages from other users only.
- The bot does not reply to itself; outgoing messages are filtered before publication.
- Startup backlog is acknowledged and ignored.
- Duplicate delivery and self-reply loops are prevented.

## Modules

### Telegram Channel

- Wrap TDLib `td::ClientManager` behind a Channel-owned `TdClient` boundary.
- Use the authorization state machine: `setTdlibParameters`, `requestQrCodeAuthentication`, `setAuthenticationPhoneNumber`, `checkAuthenticationCode`, `checkAuthenticationPassword`, and `authorizationStateReady`.
- Persist the session in `data/tdlib_db`; load API id/hash and phone settings from environment configuration.
- Run a `receive(timeout)` loop on one dedicated thread, but dispatch accepted updates to the Event Bus instead of raw callbacks.
- Filter `updateNewMessage` to owner-allowed private chats, remove outgoing/service/old messages, and extract text plus a media kind for later phases.
- Send echo text with `sendMessage` and presence with `sendChatAction` using `chatActionTyping`.

### Event Bus

- Construct `aw::tobus::InProcessBus` through `EventBusConfig`/`EventBusFactory`.
- `MessageReceivedEvent` is published; Brain subscribes and publishes `SendMessageCommand`.
- Handlers return `aw::tpl::threading::tasks::Task<void>` through `aw::tobus::EventHandler<T>`.
- Retain each move-only `aw::tobus::Subscription` for the lifetime of its module and call `co_await bus.drain()` during shutdown.

### Shared events and protocols

- Event definitions contain standard-library values and a validated 16-character lowercase hexadecimal `trace_id`.
- `IChannel` owns Telegram operations; Brain has no TDLib dependency.
- `IExternalService` is reserved for later HTTP adapters.

### Presence Simulator

- Send typing before the command is executed.
- Wait a random 1.5–3 seconds before an echo, on `async_sleep` — never a blocking sleep on the TDLib receive loop.

The response-length component an earlier draft listed here — a further delay capped at 2 seconds — is not built and is withdrawn: no rate was ever specified, the success criterion below reads 1.5–3 seconds, and an echo returns the owner's own text rather than typing out an answer. The pause is `brain::EchoDelayPolicy`'s decision (`NaturalEchoDelay` by default; the range is a tested contract), which is where a phase that sends replies someone reads as typed — Alpha 2's — adds a length component, with a rate it can name.

### Brain (stub)

- Subscribe to `MessageReceivedEvent`.
- Echo non-empty text and preserve `trace_id`, chat id, and reply-to message id.
- Publish `SendMessageCommand`; do not call Channel methods directly.

## Observability

- Text logs through `spdlog`: one record per line with timestamp, thread id, level, source location and `trace_id` in the message, on the console and in a rotating file (`logging.file` in config.json). No JSON formatter — nothing consumes the records structurally.
- One 16-character hex trace id is created per accepted message and propagated through the bus.
- Error records include a stable code and `chat_id`, `message_id`, and `user_id`; critical errors include captured exception context. Alpha 1 codes include `CHANNEL_AUTH_FAIL`, `CHANNEL_CONNECTION_FAIL`, `CHANNEL_FILTER_REJECTED`, `CHANNEL_SEND_FAIL`, and `BUS_HANDLER_FAIL`.
- Health reports uptime, last message time, active chats, and readiness/auth state.
- Prometheus metrics retain the required uptime, channel error, incoming/outgoing success/failure counters and Channel→Brain→Channel response-latency histogram. Labels remain bounded and never include user ids.

## Technical Decisions

1. QR is the first interactive path, followed by phone code and 2FA when TDLib reports those states. The valid calls are the ones TDLib's authorization state machine documents; production input is supplied by a controlled configuration/console adapter.
2. `chatTypePrivate` (the type `updateNewChat` gave the chat) from a `userTypeRegular` sender (the type `updateUser` gave them), owner allowlist, non-outgoing text, and a startup watermark are the initial filter contract. Voice/photo payloads are classified but not answered until RC 1.
3. Self-loop protection uses both TDLib `message::is_outgoing_`/own user id and a 128-entry `(chat_id, message_id)` cache with a 10-minute TTL.
4. A per-chat token bucket allows 1 outgoing message every 3 seconds with burst 2; TDLib flood-wait durations pause the bucket.
5. `InProcessBus` delivers asynchronously without ordering guarantees. Tests use `drain()` as the quiescence point and configure `EventBusConfig::on_error` to record handler failures.
6. `aw::tpl::threading::tasks::Task<void>` and `async_sleep` implement presence delays; no thread sleeps in the TDLib receive loop.

## Modules & Interfaces (as delivered)

- **Channel**: `core::channel::IChannel` — lifecycle only. The Telegram implementation is `channel_tg::TgChannel` (file-local, built through `make_channel`) behind the `ITdClient` seam; auth states, the update filter and the `(chat_id, message_id)` dedupe cache live in it, with every environment dependency injected.
- **Events**: `MessageReceivedEvent`, `SendMessageCommand`, `SendTypingCommand`, `ChannelErrorEvent`, `ChannelStoppedEvent` — the real structs in [PROJECT_CONTEXT § Core contracts](PROJECT_CONTEXT.md#core-contracts).
- **Bus**: `std::shared_ptr<aw::tobus::IEventBus>`, `aw::tobus::InProcessBus`, retained `aw::tobus::Subscription` values.
- **Brain**: `brain::EchoHandler`, a `Handler<MessageReceivedEvent>` added to the `Orchestrator` by `create_orchestrator`; no `IEchoHandler` interface — the runner is the seam.
- **Observability**: one `core::ITelemetry` (the planned `ILogger` / `IErrorReporter` / `IMetrics` / `IHealth` collapsed into it), implemented by `telemetry::Telemetry`; log lines go through `telemetry/logger.hpp`.
- **Tables**: none beyond the TDLib session directory; application memory starts in Beta 1.
- **Tests**: `channel_tg/tests` drive the real `start()` / receive loop / `stop()` through `FakeTdClient` (filter, backlog, loop guards, auth states, trace propagation); `brain/tests` cover the echo rule, per-chat ordering and the stop order; `app/tests` cover the CLI, config loading and the bounded signal path.

## Success Criteria

- [ ] Bot authenticates through QR, phone code, or 2FA.
- [ ] Session is persisted across restarts.
- [ ] Incoming private messages from the owner allowlist are processed.
- [ ] Outgoing messages are ignored and no self-reply loop occurs.
- [ ] Old startup messages are ignored.
- [ ] Bot replies with the same text.
- [ ] Typing status is shown before reply.
- [ ] Pauses before replies remain within the natural 1.5–3 second target.
- [ ] Bot runs stably without crashing and emits the required logs, errors, health, and metrics.
