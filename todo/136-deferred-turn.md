# 136 — brain,storage,app: a reply asked for in her sleep is deferred

**Status: decided, not implemented.**

## Why

[MVP Presence](mvp_presence.md) gives the sleep gate somewhere to put a turn. Initiative's quiet hours already say when
she should not write; this task adds the durable queue and the due-time tick that answer an inbound message when the
window ends, without holding the lane or dropping the message.

## Acceptance Criteria

1. The next free migration creates `deferred_turns` exactly as [MVP Presence](mvp_presence.md) § Schema states, its
   `down` drops the table and index, and `core::IDeferredTurnStore` is implemented by `lib/infra/storage` against the
   one SQLite database.
2. The gate in `TurnPipeline`: when the trigger is `inbound`, `presence.defer_replies` is on and the activity state is
   `sleeping`, it schedules one row per message of the chat's batch, due at the next quiet-window end from the injected
   local calendar, publishes nothing and returns; the pipeline's typing/pause and the model are skipped for that turn.
3. A schedule that fails — a store error — is one `Warn` and the turn proceeds immediately, so a reply is never lost
   to the deferral machinery; the same is true when `presence.defer_replies` is off.
4. `DeferredTurnScheduler` (owned and cancelled by the app like the retention job) ticks every 60 s on the injected
   clock, reads the due rows, groups them by chat, drops a row that a newer inbound message superseded (`superseded`)
   and one older than `presence.deferred_max_age_hours` (12, `expired`), publishes one
   `TurnRequestEvent{trigger=deferred}` per chat, and removes the rows it published. The app cancels it before
   `orchestrator->stop()`, so a published turn is served before the lane stops.
5. The deferred request carries the stored messages, their sender, their original `received_at` and a fresh trace; the
   turn handler treats them as the current burst, and the pipeline's normal pause, prompt, style and send stages apply.
6. `presence.defer_replies` (false) and `presence.deferred_max_age_hours` (12) arrive by
   [CONFIGURATION § Adding a setting](../docs/CONFIGURATION.md#adding-a-setting); the scheduler tick interval is a
   constant, not a setting.
7. `turn_deferred_total{status="scheduled|resumed|superseded|expired|failed"}` and `deferred_turns_pending` are served
   on `/metrics`; `DEFERRED_TURN_STORE_FAILED` (406) exists in `core/error.hpp`/`error.cpp`; the log names the trace,
   the chat and the due time, never the text.
8. `RULE-BRAIN-05` is added to `scripts/gen_domain_rules.py`: a message that arrives while she sleeps is deferred once
   to the end of the quiet window, never dropped and never answered twice, a newer inbound supersedes it, and the
   behaviour is off by default. Its tagged case lands in `test_deferred.cpp` and `docs/DOMAIN_RULES.md` is
   regenerated. `RULE-BRAIN-04` is unchanged and still drops what the lane cannot hold.
9. `lib/domains/brain/tests/test_deferred.cpp` pins: a sleeping burst schedules and sends nothing, the wake tick
   publishes one turn, a newer inbound supersedes, a row past its max age expires, a store failure answers
   immediately, a restart resumes a stored row, and a published row leaves no duplicate. `lib/infra/storage/tests/`
   pins the row round trip and the unique key.
10. `docs/MEMORY.md` § Schema, `docs/ARCHITECTURE.md` § Event Flow/§ Observability, `docs/RUNTIME.md` (metrics and
    shutdown order), `docs/CONFIGURATION.md` and `docs/DOMAIN_RULES.md` are updated.
11. `make test PRESET=gcc-15-debug` passes; `make asan && make tsan` passes (the tick's coroutine and the store's
    mutex).
12. `make local-gate PRESET=clang-22-libcxx-debug` → `GATE PASSED`.
13. One commit: `feat(brain,storage,app): a reply asked for in her sleep is deferred`; the same commit closes the
    phase: delete `todo/mvp_presence.md` and move its row in [ROADMAP](../docs/ROADMAP.md) from Planned to Delivered.

## Files

1. `lib/infra/storage/src/migrations/` (the `deferred_turns` pair), `lib/infra/storage/src/migrator.cpp`, the store
   implementation and its factory.
2. `lib/core/include/core/storage/deferred_turn_store.hpp`.
3. `lib/domains/brain/include/brain/turn_pipeline.hpp`, `brain/src/turn/` (the gate and the scheduler),
   `brain/src/orchestrator/orchestrator.cpp`, `brain/CMakeLists.txt`.
4. `lib/core/include/core/config/presence.hpp`, `lib/core/src/config/presence.cpp`, `core/config/config.hpp`,
   `core/src/config/config.cpp`, `app/config.base.json`, `lib/core/tests/config_test.cpp`.
5. `lib/core/include/core/error.hpp`, `lib/core/src/error.cpp`; `lib/core/include/core/telemetry/itelemetry.hpp`,
   `lib/infra/telemetry/src/metrics.cpp`.
6. `app/src/wiring/graph.{hpp,cpp}`, `app/src/runtime.cpp`.
7. `lib/domains/brain/tests/test_deferred.cpp`, `lib/infra/storage/tests/`, `scripts/gen_domain_rules.py`,
   `docs/DOMAIN_RULES.md`, `docs/MEMORY.md`, `docs/ARCHITECTURE.md`, `docs/RUNTIME.md`, `docs/CONFIGURATION.md`,
   `docs/ROADMAP.md`, `todo/mvp_presence.md` (deleted).

## Dependencies

- After 135.

## Out of scope

- A conversational confirmation resume: the Contacts phase's `pending_confirmations` row is the checkpoint.
- Deferring a message the lane could not hold: `RULE-BRAIN-04` still drops it.
- A "busy" acknowledgement: it would be a message during the quiet hours.
