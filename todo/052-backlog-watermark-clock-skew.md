# 052 — Backlog filter compares Telegram server time with the local clock

- **Priority:** Low
- **Category:** Correctness

## Affected files & line numbers

- `lib/channel_tg/src/tg_channel.cpp:76` — `startup_time_ = std::chrono::system_clock::now()`.
- `lib/channel_tg/src/tg_channel.cpp:337-344` — `msg.date_` (server time, whole seconds) compared with `startup_time_`.
- `lib/channel_tg/src/tg_channel.cpp:171` — the test hook that moves the watermark an hour into the past (`test_tg_channel.cpp:40-41`).

## Problem

The watermark is local wall-clock time; message dates are assigned by Telegram. If the host clock runs ahead by N seconds, every message sent in the first N seconds after start is dropped as "backlog" at `Debug` level. If it runs behind, backlog from the last N seconds before start is answered. A wall-clock step (NTP correction, manual change) between process start and the first message has the same effect. The comparison also drops messages sent in the same second as start-up because `date_` is truncated.

## Risk

Occasional ignored or unexpectedly answered messages right after a restart on hosts without time synchronisation (containers on laptops, VMs after resume).

## Acceptance Criteria

- [ ] The watermark is expressed in Telegram server time (TDLib `unix_time` option captured at authorisation) or message ids are compared against the last message known at start-up.
- [ ] The comparison is done in whole seconds with a documented tolerance.
- [ ] Tests cover local clock ahead of and behind the server by 60 s using injected time; the production class no longer needs `set_startup_time`.
