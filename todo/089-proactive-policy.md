# 089 — brain: a policy decides when she writes first

**Status: decided, not implemented.**

## Why

Initiative is what separates a companion from a responder, and it is also the fastest way to become spam.
[MVP Initiative](mvp_initiative.md) puts every bound in one policy object — a six-hour per-chat cooldown, two
messages per chat per day, quiet hours 22:00–08:00 local — so two producers can never double the budget and a test
advances a clock instead of sleeping.

## Acceptance Criteria

1. `brain::IProactiveEngine`, `ProactivePolicy` and the intent event are declared in
   `lib/domains/brain/include/brain/` / `lib/core/include/core/events/proactive.hpp`; the engine lives in
   `brain/src/character/`.
2. A 60-second tick over the injected clock (and an injected local-calendar function defaulting to
   `platform::local_calendar`, never an ambient `now()`) asks the policy whether the owner's chat may be written to;
   an allowed tick publishes one `ProactiveIntentEvent{trace_id, chat_id, sequence, reason, due_at}`.
3. The policy enforces a six-hour per-chat cooldown, two per chat per calendar day, and quiet hours 22:00–08:00 local
   with a half-open interval; `proactive.ignore_quiet_hours` (false) is the owner's explicit override and nothing else
   bypasses quiet hours.
4. The `quiet_hours` section (`start` "22:00", `end` "08:00") arrives by the procedure in
   [CONFIGURATION § Adding a setting](../docs/CONFIGURATION.md) because [MVP Presence](mvp_presence.md)'s sleep gate
   (task 135) reads the same window; the `proactive` section (`enabled` false, `cooldown_hours` 6, `daily_budget` 2,
   `ignore_quiet_hours` false) arrives beside it. A malformed `HH:MM` is `config_invalid` by key, and the feature is
   off until `enabled` is set.
5. `proactive_attempts_total` and `proactive_suppressed_total{reason}` (reason an enum) are served on `/metrics`;
   `PROACTIVE_RATE_LIMIT` and `PROACTIVE_QUIET_HOURS` exist in `core/error.hpp`/`error.cpp`; the log names the trigger
   type and the reason, never generated text.
6. The engine's clock, local-calendar function and any RNG are injected; the tick is one callable coroutine the app
   owns and cancels at shutdown, so `create_orchestrator` returns the engine to the composition root.
7. `lib/domains/brain/tests/test_proactive.cpp` pins the cooldown boundary, the daily budget across a midnight, the
   quiet-hour edges (21:59/22:00/07:59/08:00), the override, the disabled default and one intent per allowed tick.
8. `make test PRESET=gcc-15-debug` passes; `make asan && make tsan` passes.
9. `make local-gate PRESET=clang-22-libcxx-debug` → `GATE PASSED`.
10. One commit: `feat(brain): a policy decides when she writes first`, deleting this task file.

## Files

1. `lib/core/include/core/events/proactive.hpp`.
2. `lib/domains/brain/include/brain/proactive.hpp`, `lib/domains/brain/src/character/` (engine and policy),
   `lib/domains/brain/src/orchestrator/orchestrator.cpp`, `lib/domains/brain/CMakeLists.txt`.
3. `lib/core/include/core/config/quiet_hours.hpp`, `lib/core/src/config/quiet_hours.cpp`,
   `lib/core/include/core/config/proactive.hpp`, `lib/core/src/config/proactive.cpp`,
   `lib/core/include/core/config/config.hpp`, `lib/core/src/config/config.cpp`, `lib/core/src/config/sections.hpp`,
   `app/config.base.json`, `lib/core/tests/config_test.cpp`.
4. `lib/core/include/core/telemetry/itelemetry.hpp`, `lib/infra/telemetry/src/metrics.cpp`;
   `lib/core/include/core/error.hpp`, `lib/core/src/error.cpp`.
5. `lib/domains/brain/tests/test_proactive.cpp`, `app/src/runtime.cpp` (the tick coroutine), `docs/CONFIGURATION.md`.

## Dependencies

- After 088.

## Out of scope

- Turning an intent into a message and the suppression of duplicates/recent activity — task 090.
- Event triggers other than the timer: the policy is the one place a later trigger plugs into.
