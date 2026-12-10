# 135 — brain: the character knows whether she is awake

**Status: decided, not implemented.**

## Why

[MVP Presence](mvp_presence.md) needs one answer to "can she answer now?" — the same answer the deferral gate and the
proactive policy read. Mood colours what she says; this state decides whether she says it now or when the quiet hours
end.

## Acceptance Criteria

1. `brain::IActivityEngine`, `ActivityState{sleeping, idle, chatting}` and `QuietHours` are declared in
   `lib/domains/brain/include/brain/` and implemented in `brain/src/character/activity.{hpp,cpp}`; the engine takes the
   injected local-calendar and clock functions and reads no ambient time.
2. `state(chat_id, now, last_inbound_at)` returns `sleeping` inside the half-open `quiet_hours.start/end` window
   (wrapping midnight), `chatting` when the last inbound is within `presence.chatting_window_min` (10), and `idle`
   otherwise; `busy` is not a state and the header says it is `RULE-BRAIN-01`.
3. `ProactivePolicy` consumes the engine for its quiet-hours and recent-activity checks, so the two checks have one
   definition; its existing cooldown, budget and override cases stay green.
4. `presence.chatting_window_min` (10) arrives by [CONFIGURATION § Adding a setting](../docs/CONFIGURATION.md#adding-a-setting);
   `quiet_hours.start/end` is the section task 089 adds.
5. `activity_state_total{state}` is served on `/metrics` through `ITelemetry` with the enum label; the log names the
   state and the chat, never the message text.
6. `lib/domains/brain/tests/test_activity.cpp` pins the quiet-hour edges across midnight, the chatting window, the idle
   default, determinism on the injected clock and the policy's use of the engine.
7. `docs/ARCHITECTURE.md` § Event Flow and § Observability and `docs/RUNTIME.md` name the state and the metric.
8. `make test PRESET=gcc-15-debug` passes; `make asan && make tsan` passes.
9. `make local-gate PRESET=clang-22-libcxx-debug` → `GATE PASSED`.
10. One commit: `feat(brain): the character knows whether she is awake`, deleting this task file.

## Files

1. `lib/domains/brain/include/brain/activity.hpp`, `brain/src/character/activity.{hpp,cpp}`.
2. `lib/domains/brain/src/character/` (the proactive policy's call), `brain/src/orchestrator/orchestrator.cpp`,
   `brain/CMakeLists.txt`.
3. `lib/core/include/core/config/presence.hpp`, `lib/core/src/config/presence.cpp`, `core/config/config.hpp`,
   `core/src/config/config.cpp`, `app/config.base.json`, `lib/core/tests/config_test.cpp`.
4. `lib/core/include/core/telemetry/itelemetry.hpp`, `lib/infra/telemetry/src/metrics.cpp`.
5. `lib/domains/brain/tests/test_activity.cpp`, `docs/ARCHITECTURE.md`, `docs/RUNTIME.md`, `docs/CONFIGURATION.md`.

## Dependencies

- After 089 and 134.

## Out of scope

- The deferred queue and the gate that uses the state — task 136.
- Mood-coupled availability: energy shortening the window or slowing the pace waits until Mood has data.
- Persisting the state: it is derived, so there is no table and no migration.
