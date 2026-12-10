# MVP Presence

## Goal

The bot knows whether she is asleep, idle or in a conversation, and a turn that arrives while she is unavailable is
deferred to a durable timer and resumed when she is — never dropped, never blocking the one lane for hours.

## Scope

- One trigger event for every turn: inbound, proactive and deferred.
- A derived activity state: sleeping, idle, chatting.
- One shared quiet-hours window.
- A durable deferred-turn queue and its due-time tick.
- Explicit non-goal: no graph interpreter and no serialized graph state.

## Modules

### Turn trigger

- `core/events/turn.hpp`: `TurnRequestEvent{trace_id, chat_id, sequence, trigger, messages}` and
  `TurnTrigger{inbound, proactive, deferred}`.
- `brain::TurnHandler` is the one reply handler; `app/src/wiring/turn_intake` translates `MessageReceivedEvent` and
  `ProactiveIntentEvent` into it.
- The runner batches by `(chat_id, trigger)`, so a proactive or deferred turn never joins an inbound burst; the one
  lane stays one lane.

### Activity

- `IActivityEngine` in `brain/src/character/`: `state(chat_id, now, last_inbound_at)` →
  `sleeping | idle | chatting`.
- Derived from the injected local calendar and clock, the shared quiet hours and the last inbound message; no table,
  no persistence.
- `busy` is not a state: a message from another chat already waits for the one lane (`RULE-BRAIN-01`).
- The proactive policy consumes the same engine, so quiet hours and "recent activity" have one definition.

### Deferred turns

- `core::IDeferredTurnStore` over `deferred_turns` in `state.sqlite3`; one row per stored message, unique by
  `(chat_id, message_id)`.
- The gate in the turn pipeline schedules the burst when she is asleep and `presence.defer_replies` is on; a store
  failure is a `Warn` and the turn proceeds, so a reply is never lost to the deferral.
- `DeferredTurnScheduler` ticks every 60 s on the injected clock, drops a row a newer inbound superseded and one past
  `presence.deferred_max_age_hours`, and publishes one `TurnRequest{trigger=deferred}` per chat.
- A row is removed when its turn is published: at-most-once, so a crash or a stop between the publish and the turn
  cannot send twice.
- Deferral is off by default; no "busy" text is sent, because that text would itself be a message during the quiet
  hours.

## Observability

- Add `activity_state_total{state}`, `turn_deferred_total{status}` and `deferred_turns_pending`.
- Add `DEFERRED_TURN_STORE_FAILED` (406).
- Log the state, the trigger and the due time, never the message text.

## Technical Decisions

1. The pipeline is a typed class with linear stages and the tool loop as its only cycle, not an interpreter: a graph
   engine would duplicate `Handler<T>`/`HandlerRunner` and need a serialized state no feature reads.
2. One trigger event is what makes "one lane" true across inbound, proactive and deferred turns; one handler per
   trigger type would be one lane per trigger.
3. Activity is derived, never stored: the clock, the calendar and the last inbound are enough, and a stored state
   would need a migration and a consistency rule for nothing.
4. Deferral is a sleep gate, not a lane-overflow policy: `RULE-BRAIN-04` still drops what the lane cannot hold,
   loudly.
5. The durable checkpoint is a row, not a graph: `deferred_turns` is a queue, and the confirmation checkpoint the
   Contacts phase adds is `pending_confirmations`.
6. The quiet-hours window is shared with Initiative: two definitions of "night" would drift.

## Target Modules & Interfaces

- **Core**: `TurnRequestEvent`, `TurnTrigger`, `IDeferredTurnStore`.
- **Brain**: `TurnPipeline`, `TurnHandler`, `IActivityEngine`, `ActivityState`, `QuietHours`,
  `DeferredTurnScheduler`.
- **Storage**: `deferred_turns` and its store implementation in the one SQLite database.
- **App**: `wiring/turn_intake`, the scheduler's tick in `runtime.cpp`.
- **Config**: `presence.defer_replies`, `presence.deferred_max_age_hours`, `presence.chatting_window_min`;
  `quiet_hours.start/end` from Initiative.
- **Metrics/tests**: the activity boundaries, the one lane across triggers, the deferred
  schedule/resume/supersede/expiry, the store-failure fallback and the restart resume.

## Schema

Added to `state.sqlite3` ([Memory § Schema](../docs/MEMORY.md#schema)) by this phase's migration.

```sql
CREATE TABLE deferred_turns (
  chat_id INTEGER NOT NULL,
  message_id INTEGER NOT NULL,
  sender_user_id INTEGER NOT NULL,
  trace_id TEXT NOT NULL,
  text TEXT NOT NULL,
  received_at TEXT NOT NULL,
  due_at TEXT NOT NULL,
  created_at TEXT NOT NULL,
  PRIMARY KEY (chat_id, message_id)
);
CREATE INDEX deferred_turns_due_idx ON deferred_turns (due_at);
```

## Success Criteria

- [ ] She is asleep, idle or chatting, derived on the injected clock and calendar.
- [ ] A message that arrives while she sleeps is answered when she wakes, exactly once; a newer message supersedes
      it.
- [ ] Inbound, proactive and deferred turns leave one trigger event and one lane; no two turns for one chat run at
      once.
- [ ] Deferral is off by default; a store failure never costs a reply.
- [ ] No new dependency and no graph engine.
