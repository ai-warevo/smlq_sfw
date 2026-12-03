# 010 — Auth prompts read `std::cin` on the TDLib receive thread

- **Priority:** High
- **Category:** Reliability / Threading / Auth

## Affected files & line numbers

- `lib/channel_tg/src/tg_channel.cpp:239-247` — `authorizationStateWaitCode` / `WaitPassword` call the prompts from the update dispatcher.
- `lib/channel_tg/src/tg_channel.cpp:276-283` — `prompt_and_send_code()` blocks in `std::cin >> code`.
- `lib/channel_tg/src/tg_channel.cpp:285-292` — `prompt_and_send_password()` blocks in `std::cin >> pw`.
- `lib/channel_tg/src/tg_channel.cpp:93-108` — the only thread allowed to call `ClientManager::receive()`.
- `lib/channel_tg/src/tg_channel.cpp:113-121`, `:65-71` — `stop()` and the destructor join that thread without a timeout.
- `compose.yml:25-43` — the service has neither `tty` nor `stdin_open`.

## Problem

1. While the prompt waits, the receive loop is stopped: no TDLib update or response is processed.
2. `stop()` and `~TgChannel` block in `join()` until the operator types something. SIGTERM during a prompt cannot shut the process down.
3. Without stdin (the Compose service, systemd, CI) the read fails at EOF immediately; the `if` body is skipped, nothing is sent, nothing is logged, and authentication is stuck silently.
4. `operator>>` reads one whitespace-delimited token: a 2FA password containing a space is truncated. The password is echoed by the terminal and stays in a `std::string` that is never cleared.

## Risk

Unkillable process during first login (ends in SIGKILL, no TDLib close); a silent, permanent "not authorized" state in containers; failed 2FA for valid passwords.

## Acceptance Criteria

- [ ] Credential input goes through an injected provider interface owned by the channel; the receive thread never performs blocking console I/O.
- [ ] `stop()` during a pending prompt returns within a bounded time (test with a provider that never answers).
- [ ] Unavailable input (EOF, no TTY) is logged at `Error` with `core::ErrorCode::channel_auth_fail` and reported as a terminal channel state (task 008).
- [ ] Passwords are read as a whole line, without terminal echo when stdin is a TTY, and the buffer is cleared after use; neither code nor password is logged.
- [ ] Unit tests drive `WaitCode` and `WaitPassword` with a fake provider and assert the `checkAuthenticationCode` / `checkAuthenticationPassword` requests (needs task 032).
- [ ] `README.md` documents how to complete first-time authentication under Docker.
