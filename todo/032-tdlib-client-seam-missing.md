# 032 — No seam around `td::ClientManager`; outbound requests cannot be tested

- **Priority:** Medium
- **Category:** Testability / Architecture

## Affected files & line numbers

- `lib/channel_tg/src/tg_channel.cpp:186-193` — `send_request` drops requests when `client_manager_` is null, which is the state in every unit test.
- `lib/channel_tg/src/tg_channel.cpp:84-108` — `ClientManager` is created and polled inside `start()`.
- `lib/channel_tg/src/tg_channel.cpp:489-491` — concrete TDLib members.
- `lib/channel_tg/tests/test_tg_channel.cpp:222-227`, `:255-281` — tests state "requests are dropped" and end in `SUCCEED()`.
- `docs/mvp_alpha1.md:18` — "Wrap TDLib `td::ClientManager` behind a Channel-owned `TdClient` boundary."
- `docs/mvp_infra.md:147` — "fake TDLib query/update source" is a required test seam.

## Problem

Nothing verifies what the channel sends to Telegram: the content of `setTdlibParameters`, `sendMessage` (chat id, text, reply-to), `sendChatAction`, `viewMessages`, the auth requests, or their order. `start()` cannot run in a test because it opens a real TDLib client. The "request dropped — client not started" branch exists mainly to let tests pass through the production path without a client.

## Risk

The outbound half of the adapter — the part that acts on a real Telegram account — is untested; regressions such as a wrong `chat_id` or a missing `reply_to` cannot be caught.

## Acceptance Criteria

- [ ] A small internal interface (`send(query_id, function)`, `receive(timeout)`) wraps `td::ClientManager`; `TgChannel` receives it through its constructor; the production implementation is the only code that includes `td/telegram/Client.h`.
- [ ] A fake implementation records sent functions and replays scripted updates and responses.
- [ ] Tests assert the exact requests for: start-up, each authorisation state, `send` with and without `reply_to_message_id`, `send_typing`, and `viewMessages` on an accepted message.
- [ ] `start()`, the receive loop, and `stop()` run under test with the fake.
- [ ] A request issued without a started client is a programming error reported at `Error`, not a `Warn`.
