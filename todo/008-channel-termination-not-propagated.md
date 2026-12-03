# 008 — A closed or logged-out TDLib session leaves a zombie process

- **Priority:** High
- **Category:** Reliability / Supervision

## Affected files & line numbers

- `lib/channel_tg/src/tg_channel.cpp:256-259` — `authorizationStateLoggingOut` only clears `is_authorized_`.
- `lib/channel_tg/src/tg_channel.cpp:265-268` — `authorizationStateClosed` only sets `is_running_ = false`.
- `lib/channel_tg/src/tg_channel.cpp:96-107` — the receive loop exits; nobody is told.
- `app/src/app.cpp:105-108` — the main loop watches only the signal flag.
- `lib/core/include/core/channel/ichannel.hpp:10-21` — the interface has no way to report termination.
- `lib/core/include/core/error.hpp:15-16` — `channel_auth_fail` / `channel_connection_fail` exist and are unused.

## Problem

When the session is terminated from another device, when TDLib closes after a fatal error, or when the account is logged out, the receive thread ends and the channel is permanently dead. `app::run` keeps sleeping in its 100 ms poll loop: the process stays up, logs nothing further, answers nothing, and still drops every `SendMessageCommand` with a `Warn`.

## Risk

Silent total outage. Container restart policies (`restart: unless-stopped`, `restart: always`) never fire because the process does not exit, and there is no health endpoint (task 035) to expose the state.

## Acceptance Criteria

- [ ] The channel reports terminal states through the bus (for example a `ChannelErrorEvent` carrying a `core::ErrorCode` and a message), logged at `Critical` before publication.
- [ ] `app::run` subscribes, initiates the normal shutdown sequence, and returns a non-zero exit code (task 009).
- [ ] Unit tests feed `authorizationStateLoggingOut` and `authorizationStateClosed` through the test seam and assert the published event and its error code.
- [ ] A voluntary `stop()` does not raise the error event.
