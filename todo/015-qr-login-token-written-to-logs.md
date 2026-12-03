# 015 — The QR login link is written to the console log and the log file

- **Priority:** Medium
- **Category:** Security / Secret leakage

## Affected files & line numbers

- `lib/channel_tg/src/tg_channel.cpp:234` — `tel::Info("channel_tg: auth — QR ready, link={}", s.link_);`
- `lib/telemetry/src/logger.cpp:41-45` — every record goes to stdout and to `smlq_sfw.log`.
- `lib/channel_tg/src/tg_channel.cpp:481-482` — the stderr fallback for the operator, which is the intended channel.

## Problem

`authorizationStateWaitOtherDeviceConfirmation::link_` is a `tg://login?token=…` link. Whichever logged-in Telegram account opens it first becomes the account this TDLib client is authorised as. The link is logged at `Info`, the production default, so each token (TDLib re-issues it when it expires) is persisted in the log file, in `docker logs`, and in any log shipping. `docs/PROJECT_CONTEXT.md:22` requires session material to be treated as a secret.

## Risk

A party with read access to the logs during the token's validity window can confirm the login with their own account: the bot then runs under a foreign account, and the owner's first-time setup is hijacked or denied. Log excerpts pasted into bug reports carry live tokens.

## Acceptance Criteria

- [ ] The link is never passed to `tel::*` at any level; the log line states only that a QR code is ready.
- [ ] The link reaches the operator only through the interactive channel (QR render or stderr fallback).
- [ ] A test feeds `authorizationStateWaitOtherDeviceConfirmation` with a known token and asserts that the token is absent from captured log output.
- [ ] `AGENTS.md` logging section lists values that must never be logged: login links, auth codes, 2FA passwords, `api_hash`.
