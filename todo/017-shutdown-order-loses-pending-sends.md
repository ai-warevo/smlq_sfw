# 017 — Channel stops receiving before the bus is drained; TDLib is never closed explicitly

- **Priority:** Medium
- **Category:** Lifecycle / Graceful shutdown

## Affected files & line numbers

- `lib/channel_tg/src/tg_channel.cpp:113-126` — `stop()` joins the receive thread first, then awaits `bus_->drain()`.
- `lib/channel_tg/src/tg_channel.cpp:65-72` — the destructor relies on `~ClientManager` to close TDLib.
- `app/src/app.cpp:110-116` — shutdown sequence in the composition root.

Evidence: `../td/td/telegram/Client.cpp:570-581` — `~ClientManager` closes every client and loops on `receive(0.1)` until all are closed, with no upper bound.

## Problem

- `SendMessageCommand` handlers that are still in flight run during `drain()`, after the receive loop has stopped. Their `sendMessage` requests are queued in TDLib, but no response or `updateMessageSendFailed` is ever read, and the client is closed immediately afterwards.
- The channel drains a bus it does not own; the composition root is the component that knows when all publishers have stopped.
- Closing TDLib happens implicitly in a destructor, after `Logger::Shutdown()`, outside any timeout, and invisible in the log.

## Risk

Replies accepted just before shutdown are lost or left in "sending" state and may be re-sent on the next start. A hanging TDLib close blocks process exit with no diagnostics.

## Acceptance Criteria

- [ ] Shutdown order is: stop accepting new updates → stop Brain and wait for its tasks (task 003) → drain the bus → wait for pending sends or a deadline → send `td_api::close` and process updates until `authorizationStateClosed` or a deadline → join the receive thread → destroy `ClientManager`.
- [ ] The bus is drained by `app::run`, not by `TgChannel::stop()`.
- [ ] Each step logs at `Info`; a step that hits its deadline logs at `Error` and shutdown continues.
- [ ] A test with a fake TDLib client (task 032) asserts that a command published immediately before `stop()` reaches the client before `close`.
