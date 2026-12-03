# 022 — Send results are never observed and responses are matched by type, not by request

- **Priority:** Medium
- **Category:** Reliability / Observability

## Affected files & line numbers

- `lib/channel_tg/src/tg_channel.cpp:186-193` — `send_request` allocates a query id and forgets it.
- `lib/channel_tg/src/tg_channel.cpp:405-430` — `handle_query_response` branches on the result's type id: any `td_api::user` is treated as the `getMe` answer, any `td_api::users` as the `getContacts` answer; errors carry only `req_id`.
- `lib/channel_tg/src/tg_channel.cpp:366-398` — `updateMessageSendSucceeded` and `updateMessageSendFailed` are not handled.
- `lib/channel_tg/src/tg_channel.cpp:128-153` — `send()` logs "sending" and returns; `trace_id` is not associated with the request.

## Problem

`sendMessage` returns a provisional message; the real outcome arrives later as `updateMessageSendSucceeded` or `updateMessageSendFailed`. Both are ignored, so a failed delivery leaves no trace. For immediate errors the log line contains a request number that maps to nothing: the operator cannot tell which chat, which `trace_id`, or even which API call failed. Dispatching by result type will misroute the first future call that also returns `user` or `users` (for example `getUser`, `searchContacts`), silently overwriting `self_user_id_` or the allowlist.

## Risk

Undiagnosable delivery failures, contradicting the "reproducible from the log alone" rule in `AGENTS.md`; a latent allowlist corruption path.

## Acceptance Criteria

- [ ] Each request registers `{query id → request kind, trace_id, chat_id}`; the entry is removed when its response arrives, and the table is bounded.
- [ ] Responses are dispatched by request kind; `self_user_id_` changes only on the `getMe` response and the allowlist only on the `getContacts` response.
- [ ] Error responses are logged at `Error` with request kind, `trace_id`, chat id, TDLib code and message, and mapped to a `core::ErrorCode`.
- [ ] `updateMessageSendSucceeded` logs at `Debug`; `updateMessageSendFailed` logs at `Error` with the original `trace_id`.
- [ ] Tests: an unrelated `td_api::user` response does not change `self_user_id_`; a send error log contains the `trace_id`.
