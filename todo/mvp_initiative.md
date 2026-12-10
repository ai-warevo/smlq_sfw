# MVP Initiative

## Goal

The bot writes first: on a schedule and on a meaningful trigger she sends one message of her own, within a policy that makes it rare, quiet at night and never repetitive.

## Scope

- A timer and event triggers that produce a proactive intent.
- One policy for cooldown, daily budget and quiet hours.
- Suppression that is recorded instead of retried.

## Modules

### Proactive engine

- `IProactiveEngine` in `brain/src/character/`: `tick()`, `on_event()`, `allow()`, `ProactivePolicy`. The engine and its policy are Brain's own (one implementation, one consumer), so they stay in the domain; the files live in the `character/` ladder directory. Only `ProactiveIntentEvent` crosses to the bus, and that stays in `core/events/`.
- A 60-second tick over the injected clock plus the event triggers a phase names; an eligible intent becomes `ProactiveIntentEvent{trace_id, reason, due_at}` on the bus.
- Policy: a six-hour per-chat cooldown, two proactive messages per chat per day, the shared `quiet_hours` window
  22:00–08:00 local; the owner can override quiet hours explicitly. The shared window is what
  [MVP Presence](mvp_presence.md)'s sleep gate reads too, so "night" has one definition.

### Brain

- The reply path is first extracted into `brain::TurnPipeline` (task 133), so this phase's handler calls the same
  context, generation and send stages as an inbound turn; task 134 later feeds the intent through the one turn trigger.
- Brain remains the only decision maker: it consumes the intent, checks the policy, requests a generation and
  publishes `SendMessageCommand`.
- A proactive generation uses the same reply generation path, timeout, retry, validation, per-chat serialization and two-request global cap as the reply path ([ARCHITECTURE § Event Flow](../docs/ARCHITECTURE.md#event-flow)); the reply is plain text, and the tool loop applies once Tools lands.
- Duplicate content, recent user activity and resource limits suppress the intent; the suppression reason is recorded, never retried in a loop.

## Observability

- Add `proactive_attempts_total`, `proactive_sent_total` and `proactive_suppressed_total{reason}`.
- Add `PROACTIVE_RATE_LIMIT` and `PROACTIVE_QUIET_HOURS`.
- Log the trigger type, the due time and the suppression reason, never the generated text.

## Technical Decisions

1. Scheduler and event triggers share one policy: two producers must not double the budget.
2. Suppression is final for that occurrence — a missed proactive message is not a backlog.
3. A proactive intent needs a recorded reason and an auditable decision before a command is published.
4. The bounds live in the policy object, not in the handlers, so a test advances the clock instead of sleeping.

## Target Modules & Interfaces

- **Proactive**: `IProactiveEngine` and `ProactivePolicy` in `brain/src/character/`; `ProactiveIntentEvent` in `core/events/`.
- **Brain**: a `ProactiveIntentHandler` added by `create_orchestrator`.
- **Config**: `proactive.enabled` (false until the operator opts in), the cooldown, the daily budget and the quiet hours.
- **Metrics/tests**: cooldown boundary, daily budget, quiet hours, duplicate suppression, two producers one budget.

## Success Criteria

- [ ] The bot writes first on an approved schedule or trigger.
- [ ] Proactive messages obey the cooldown, the daily budget and quiet hours.
- [ ] A suppressed intent is recorded, not retried.
- [ ] The bot asks questions and shows interest without becoming spammy.
