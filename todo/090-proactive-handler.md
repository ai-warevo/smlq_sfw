# 090 — brain,app: a proactive intent becomes one message

**Status: decided, not implemented.**

## Why

An allowed intent is still not a message. [MVP Initiative](mvp_initiative.md) § Brain keeps Brain the only decision
maker: it consumes the intent, generates with the same path and bounds as a reply, sends through the channel, and
records a suppression instead of retrying it.

## Acceptance Criteria

1. `ProactiveIntentHandler` is declared in `brain/src/character/` and added by `create_orchestrator`; it consumes
   `ProactiveIntentEvent` and publishes one `SendMessageCommand` for an accepted intent.
2. The handler runs on the orchestrator's lane: the event type is keyed for the runner without pretending to be a
   chat message — the runner's key concept is widened to accept an event that carries its own `chat_id` and a
   monotonic `sequence`, and `MessageReceivedEvent` keeps today's shape and ordering. Per-chat exclusivity holds
   because the policy's six-hour cooldown means no reply is in flight for that chat; the global request cap is the
   model client's own bound.
3. A generation uses the same reply path — plain text, and the tool loop once Tools lands — with the reply's
   timeout, retry policy and output validation; a failed generation is a suppression, not a retry loop, and the
   reason is recorded.
4. Suppression is final for that occurrence, never a backlog: duplicate content, recent user activity and a resource
   limit each produce one `proactive_suppressed_total{reason}` increment and one record naming the reason and the
   `trace_id`, with no message sent.
5. `proactive_sent_total` is served on `/metrics`; the generated text is never logged and never reaches a label.
6. `create_orchestrator` wires the handler (and the engine of task 089) from the injected seams; the app starts and
   cancels the tick with the rest of the run, in the shutdown order documented in `runtime.cpp`.
7. `lib/domains/brain/tests/test_proactive.cpp` pins: an accepted intent publishes exactly one send, a duplicate is
   suppressed, recent activity suppresses, a generation failure suppresses, and a stop cancels the in-flight work
   without a send.
8. `docs/ARCHITECTURE.md` § Event Flow names the intent path, and `docs/DOMAIN_RULES.md` stays correct (no new rule —
   the bounds belong to the phase plan's policy, not the catalog).
9. `make test PRESET=gcc-15-debug` passes; `make asan && make tsan` passes.
10. `make local-gate PRESET=clang-22-libcxx-debug` → `GATE PASSED`.
11. One commit: `feat(brain,app): a proactive intent becomes one message`.
12. The same commit closes the phase: delete `todo/mvp_initiative.md` and move its row in
    [ROADMAP](../docs/ROADMAP.md) from Planned to Delivered with the one-line summary.

## Files

1. `lib/domains/brain/include/brain/handler.hpp` (the widened key concept), `brain/orchestrator.hpp`,
   `brain/src/character/` (the handler), `brain/src/orchestrator/orchestrator.cpp`.
2. `app/src/runtime.cpp`, `app/src/wiring/graph.{hpp,cpp}` (starting and cancelling the tick).
3. `lib/domains/brain/tests/test_proactive.cpp`, `lib/domains/brain/tests/test_lane_order.cpp` if the concept change
   touches it.
4. `docs/ARCHITECTURE.md`, `docs/ROADMAP.md`, `todo/mvp_initiative.md` (deleted).

## Dependencies

- After 089.

## Out of scope

- Event triggers other than the timer.
- Proactive media (a generated photo or voice): those tools arrive later and the policy still gates the intent.
