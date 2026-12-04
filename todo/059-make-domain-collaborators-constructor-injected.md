# 059 — Three domain classes still build their own collaborators: echo delay, wall-clock reads and default arguments

- **Priority:** Medium
- **Category:** Architecture / Testability

## Affected files & line numbers

- `lib/brain/src/orchestrator.cpp:73,107` — `std::chrono::steady_clock::now()` read directly for the processing-time observation.
- `lib/brain/src/orchestrator.cpp:85-91` — `static std::mt19937 gen{std::random_device{}()}` and `async_sleep(...)` are called inline in `echo_task`; the delay policy and the sleeper are not injectable.
- `lib/brain/include/brain/orchestrator.hpp:26` — `telemetry = std::make_shared<core::ITelemetry>()` default argument: the constructor builds a collaborator when the caller omits it.
- `lib/channel_tg/src/tg_channel.cpp:59-61` — `make_trace_id()` keeps a function-local `static std::random_device` / `std::mt19937_64` created at first call.
- `lib/channel_tg/src/tg_channel.cpp:403` — `startup_time_ = std::chrono::system_clock::now()`: a wall-clock read that bypasses the injected `steady_clock_fn`.
- `lib/channel_tg/src/tg_channel.cpp:422-423` and `:926` — `contacts_retry_at_` is compared against and set from `std::chrono::steady_clock::now()` although the channel already owns `now_fn_` (`:522`); `FakeClock::advance()` cannot drive the contacts back-off.
- `lib/channel_tg/src/tg_channel.cpp:408` — `std::filesystem::create_directories(config_.tdlib_db_path)` runs inside `open()`; tests touch the real filesystem.
- `lib/channel_tg/include/channel_tg/tg_channel.hpp:18` — `telemetry = std::make_shared<core::ITelemetry>()` default argument.
- `lib/brain/tests/test_echo.cpp:23,35-38,75-76`, `lib/brain/tests/test_orchestrator.cpp:122-123` — the suite waits out the real 1.5–3 s delay (`sleep_for(3200ms)`); the delay bounds themselves are never asserted.

## Problem

Every collaborator of `TgChannel` and `Orchestrator` that is a *service* is already an injected seam (`IEventBus`, `ITelemetry`, `ITdClient`, QR renderer, auth input). Three kinds of dependency are still hardcoded, and each one is exactly what a unit test cannot control:

1. **Time.** `TgChannel` has `steady_clock_fn` but uses it only for the token buckets; the contacts retry and the uptime stamp read the real clock. `Orchestrator` reads `steady_clock::now()` for `observe_processing` with no seam at all.
2. **Delay.** `Orchestrator` calls `aw::tpl async_sleep` directly with a `static` RNG for the duration. A test that wants to check "typing is published before the reply" has to wait seconds, and a test that wants to check "the reply delay is within `[1500, 3000]` ms" has nothing to call.
3. **Default-constructed collaborators.** `Orchestrator(bus)` and `create_channel(bus, cfg)` silently build a no-op `ITelemetry`. That is a domain constructor *deciding* a dependency, which is the composition root's job, and it lets a caller forget telemetry exists and get a bot whose `/metrics` stays at zero without any warning.

Plus two shared helper-level hardcodes that break the "no service dependency outside `app/`" rule: `make_trace_id()` seeds a process-wide engine (also the subject of [012](012-data-race-shared-static-rng.md)), and `open()` writes to the filesystem before any seam is consulted.

## Risk

- Tests cannot make the channel's contacts back-off fire, cannot check echo ordering without real time, and cannot assert the documented delay contract ([054](054-echo-test-real-sleep.md)).
- The static engines are a data race once two pool threads reach them (012); injecting the generator is the structural fix, `thread_local` only the local one.
- A domain that builds its own telemetry can be wired into a process where the metrics endpoint reports nothing while the bot works — an outage nobody sees.

## Target design

Keep the existing seams; add the missing ones as small `std::function` aliases next to the domain that uses them (the `tg_channel_factory.hpp` pattern), not as new `core` interfaces — nothing outside the domain needs to swap them, and a `core` interface would widen the public contract for a test-only need.

- `brain`: `using sleep_fn = aw::tpl::threading::tasks::Task<void>(std::chrono::milliseconds, aw::tpl::threading::CancellationToken)`; `struct EchoDelayPolicy { virtual ~EchoDelayPolicy() = default; virtual std::chrono::milliseconds pick() = 0; }` with `NaturalEchoDelay` (1500–3000 ms, thread-safe engine) as the production implementation in `lib/brain/src/`. `Orchestrator(bus, telemetry, sleep, delay_policy, steady_clock_fn)` — every parameter explicit, no defaults.
- `channel_tg`: route `startup_time_`, `contacts_retry_at_` and both `now()` uses through `now_fn_`; add a `steady_clock_fn`-shaped `system_clock_fn` for `startup_time_` (or derive uptime from the steady clock and drop the wall-clock read); make `make_trace_id` a member that uses a `trace_id_fn` seam, defaulting to a thread-safe production generator in `create_channel()`.
- Remove the `telemetry` default arguments from `Orchestrator` and `create_channel`; `app` passes the real object (it already does).
- `open()`: create the database directory through an injected `mkdir_fn` so the channel test never touches the real filesystem (today it writes `tdlib_db_path` under the temp dir — fine, but undocumented).

## Acceptance Criteria

- [ ] `Orchestrator` and `TgChannel` constructors take every collaborator explicitly; `std::make_shared<core::ITelemetry>()` appears in `app/src/app.cpp` and tests only.
- [ ] No `std::chrono::*::now()` call remains in `lib/brain/src/` or `lib/channel_tg/src/`; the injected clocks are used for the processing-time observation, `startup_time_`, and the contacts back-off. A `channel_tg` test advances `FakeClock` by the retry delay and observes a second `getContacts` without sleeping.
- [ ] `echo_task` obtains its delay from the injected policy and sleeps through the injected sleeper; `lib/brain` tests run with zero delay and no `sleep_for(3200ms)` remains. A separate test samples the production policy and asserts every value lies in `[1500, 3000]` ms.
- [ ] Neither domain owns a function-local `static` random engine; the trace-id generator is injectable and a test drives it from several threads cleanly under `make tsan` (closes the structural half of 012).
- [ ] The delay range is no longer duplicated: it lives in the policy and `docs/mvp_alpha1.md` points at it.
- [ ] `ARCHITECTURE.md` § Constructor injection lists the seams of each domain; `AGENTS.md` names the rule.
- [ ] `make gate PRESET=clang-22-libcxx-debug`, `make test PRESET=gcc-15-debug`, `make asan && make tsan` pass.
