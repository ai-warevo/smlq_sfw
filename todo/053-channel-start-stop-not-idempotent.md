# 053 — `TgChannel::start()` / `stop()` are not safe to repeat or interleave

- **Priority:** Low
- **Category:** Lifecycle / Robustness

## Affected files & line numbers

- `lib/channel_tg/src/tg_channel.cpp:74-111` — `start()` assigns `client_manager_`, `client_id_`, `startup_time_`, and `receive_thread_` unconditionally.
- `lib/channel_tg/src/tg_channel.cpp:113-126` — `stop()` reads and joins `receive_thread_`.
- `lib/channel_tg/src/tg_channel.cpp:65-72` — the destructor does the same.
- `lib/channel_tg/src/tg_channel.cpp:489-496` — the members involved; only the three flags/counters are atomic.
- `app/src/app.cpp:91,116` — `start()` runs as a detached pool task; `stop()` may be requested before it has executed.

## Problem

- A second `start()` assigns to a joinable `std::thread`, which calls `std::terminate`, and replaces a `ClientManager` the old thread is still using.
- `start()` and `stop()` execute on different pool threads with no synchronisation on `receive_thread_` or `client_manager_`. A signal that arrives immediately after launch lets `stop()` finish first; `start()` then creates the client and thread after "stopped" was logged, and only the destructor cleans up.
- `start()` after `authorizationStateClosed` cannot work because TDLib requires a new client id, which is not documented or checked.

## Risk

Process abort or a channel running after shutdown was reported, in early-signal and restart scenarios.

## Acceptance Criteria

- [ ] An explicit state (`idle → starting → running → stopping → stopped`) guarded by a mutex or atomic compare-exchange makes repeated `start()`/`stop()` no-ops with a `Warn`.
- [ ] `stop()` requested before or during `start()` results in a channel that is stopped and owns no thread.
- [ ] Tests (with the fake client of task 032): double start, double stop, stop before start completes, start after stop; clean under TSan.
