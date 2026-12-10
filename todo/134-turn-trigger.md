# 134 — core,brain,app: every turn starts from one trigger

**Status: decided, not implemented.**

## Why

[MVP Presence](mvp_presence.md) makes the one lane true for every turn. Today each `add_handler<T>` creates its own
`HandlerRunner` and its own lane, so task 090's proactive handler would run beside the reply handler rather than after
it. One `TurnRequestEvent`, consumed by one turn handler and fed by an app-wiring intake, is the smallest change that
keeps one lane and one pipeline.

## Acceptance Criteria

1. `core/events/turn.hpp` declares `TurnTrigger{inbound, proactive, deferred}` and
   `TurnRequestEvent{trace_id, chat_id, sequence, trigger, std::vector<core::channel::IncomingMessage> messages}`; the
   struct starts with `trace_id` (`events::HasTraceFirst`) and `TurnTrigger` moves out of Brain's pipeline header.
2. `brain::TurnHandler` replaces `LlmHandler` as the one reply handler added by `create_orchestrator`; it builds a
   `TurnInput` from a coarse batch and calls `TurnPipeline`.
3. `HandlerRunner` gains an injected batch-key predicate (default: one key) beside `priority`; the orchestrator passes
   it for the turn handler, which keys a batch by `(chat_id, trigger)`. A proactive or deferred request never joins an
   inbound burst; the batch is sorted by `sequence` and answered once, as before.
4. `app/src/wiring/turn_intake.{hpp,cpp}` subscribes to `MessageReceivedEvent` and `ProactiveIntentEvent` and
   publishes one `TurnRequestEvent` each (trigger `inbound` / `proactive`, the message's trace and id preserved); the
   `Graph` owns its subscription and `runtime.cpp` cancels it before the bus drain.
5. `ProactiveIntentHandler` is deleted; its duplicate-content and recent-activity checks move into the pipeline's
   gate/send stage keyed by `TurnTrigger::proactive`, while the engine of 089 still owns the policy that publishes the
   intent.
6. `RULE-BRAIN-01` in `scripts/gen_domain_rules.py` states one lane for every turn, its owner becomes the turn
   handler/runner, and `docs/DOMAIN_RULES.md` is regenerated; its pinned cases stay green and one new case pins that a
   proactive intent cannot run beside an inbound turn.
7. `docs/ARCHITECTURE.md` § Event Flow, § Domain Boundaries and § Constructor Injection describe the intake, the turn
   handler and the batch key; `docs/RUNTIME.md`'s shutdown order names the intake.
8. `lib/domains/brain/tests/test_turn.cpp` pins the intake translation, the batch key, the sequence order, one lane
   across triggers and the proactive trigger's checks; the existing lane tests stay green.
9. `make test PRESET=gcc-15-debug` passes; `make asan && make tsan` passes.
10. `make local-gate PRESET=clang-22-libcxx-debug` → `GATE PASSED`.
11. One commit: `feat(core,brain,app): every turn starts from one trigger`, deleting this task file.

## Files

1. `lib/core/include/core/events/turn.hpp`.
2. `lib/domains/brain/include/brain/handler.hpp` (the batch-key predicate), `brain/orchestrator.hpp`, `brain/src/turn/`,
   `brain/src/handlers/llm_handler.*` → `turn_handler.*`, `brain/src/orchestrator/orchestrator.cpp`.
3. `app/src/wiring/turn_intake.{hpp,cpp}`, `app/src/wiring/graph.{hpp,cpp}`, `app/src/runtime.cpp`.
4. `scripts/gen_domain_rules.py`, `docs/DOMAIN_RULES.md`, `docs/ARCHITECTURE.md`, `docs/RUNTIME.md`.
5. `lib/domains/brain/tests/test_turn.cpp`, `test_lane_order.cpp`, `test_orchestrator.cpp`, `app/tests/` (the graph's
   new member).

## Dependencies

- After 090 and 133.

## Out of scope

- The activity state and the deferred queue — tasks 135 and 136.
- A confirmation trigger: the Contacts phase's pending row is the checkpoint, and a conversational resume waits for it.
- A second lane or a per-chat mutex: the one lane is the contract.
