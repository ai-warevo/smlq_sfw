# 025 — A rejected auth code or 2FA password leaves authentication stuck

- **Priority:** Medium
- **Category:** Reliability / Auth

## Affected files & line numbers

- `lib/channel_tg/src/tg_channel.cpp:276-292` — one prompt per state update, one request sent.
- `lib/channel_tg/src/tg_channel.cpp:426-429` — the error response is logged and dropped.
- `lib/channel_tg/src/tg_channel.cpp:216-274` — the state machine reacts only to `updateAuthorizationState`.
- `lib/channel_tg/src/tg_channel.cpp:270-272` — `authorizationStateWaitEmailAddress`, `WaitEmailCode`, and `WaitRegistration` are "unhandled" with a `Warn`.

## Problem

When `checkAuthenticationCode` or `checkAuthenticationPassword` is rejected (`PHONE_CODE_INVALID`, `PASSWORD_HASH_INVALID`), TDLib answers the query with an error and stays in the same authorisation state without emitting a new state update. The channel therefore never prompts again: after one typo the process must be restarted. The same dead end applies to a rejected `setTdlibParameters` and to authorisation states the switch does not handle.

## Risk

First-time setup fails on a single mistyped character and looks like a hang; unsupported account configurations (login e-mail) fail without guidance.

## Acceptance Criteria

- [ ] Auth requests are tracked by query id (task 022); an error response to an auth request is logged at `Error` with `core::ErrorCode::channel_auth_fail` and triggers a re-prompt, limited to a configured number of attempts.
- [ ] After the attempt limit, or on a non-retryable error, the channel enters the terminal error state (task 008).
- [ ] States the channel cannot satisfy are logged at `Error` naming the state and the required operator action, then treated as terminal.
- [ ] Tests: wrong password followed by correct password reaches `Ready`; attempt limit produces the terminal event.
