# MVP Beta 2 — Initiative, Emotions, Personality

## Goal

The bot takes measured initiative, maintains an explicit emotional state, and speaks in its approved owner-derived style while continuing to use memory and LLM replies.

## Scope

- Emotional state with bounded valence, arousal, and energy.
- Scheduled and event-triggered proactive behavior.
- Versioned personality and communication style from an owner-approved corpus.
- Prompt composition that includes mood, personality, recent conversation, and memory.

## Modules

### Mood Engine

- Maintain `{valence: -1..1, arousal: 0..1, energy: 0..1}` per chat with labels `sad`, `neutral`, and `happy`.
- Update at most once per accepted user message; clamp all deltas and persist transitions.
- Convert state to short style guidance; mood cannot override user intent, safety, or facts.

### Proactive Engine

- Evaluate timers every 60 seconds and event triggers immediately.
- Enforce a six-hour per-chat cooldown, two proactive messages per chat per day, and quiet hours 22:00–08:00 local time.
- Suppress duplicate content, recent-user-activity conflicts, and resource-limit violations; record suppression rather than retrying.

### Personality Engine

- Keep a versioned system prompt and a small set of approved style examples.
- Build examples only from owner-opted-in Telegram exports or manually approved text.
- Redact phone numbers, tokens, and third-party private content before storage or prompt inclusion.

### Prompt Builder and Brain

- Add mood and personality sections to the Alpha 2/Beta 1 prompt budget.
- Brain remains the only decision maker: it subscribes to `ProactiveIntentEvent`, checks policy, requests generation, and publishes `SendMessageCommand`.

## Observability

- Preserve structured logs, trace ids, error context, Alpha 1/2 metrics, and memory metrics.
- Add `mood_updates_total`, `proactive_attempts_total`, `proactive_sent_total`, `proactive_suppressed_total`, and `personality_profile_load_total`.
- Add `PROACTIVE_RATE_LIMIT`, `PROACTIVE_QUIET_HOURS`, `MOOD_STATE_INVALID`, and `PERSONALITY_DATA_UNAVAILABLE` error codes.
- Log profile version, mood transition reason, trigger type, and suppression reason without logging private corpus text.

## Technical Decisions

1. Use the simple bounded continuous mood model rather than a large emotion taxonomy; it is explainable, persisted, and sufficient to influence style.
2. LLM suggestions can propose mood deltas, but the deterministic engine validates and clamps them before persistence.
3. Scheduler and event triggers share one cooldown/budget policy. The owner can explicitly override quiet hours.
4. Proactive generation uses the same JSON response schema, timeout, retry, per-chat serialization, and two-request global cap as the reply path ([ARCHITECTURE § Event Flow](../docs/ARCHITECTURE.md#event-flow)).
5. Personality is a versioned data record, not an automatically self-modifying prompt. A new corpus version requires approval and a rebuild of examples.
6. Proactive actions require `MessageReceivedEvent` context, a timer/trigger reason, and an auditable decision before publishing a command.

## Target Modules & Interfaces

- **Mood**: `IMoodEngine::state(chat_id)`, `update(chat_id, MoodSignal)`, `MoodState`.
- **Proactive**: `IProactiveEngine::tick`, `on_event`, `allow`, `ProactivePolicy`.
- **Personality**: `IPersonalityEngine::system_prompt`, `style_examples`, `ProfileVersion`.
- **Brain/events**: `ProactiveIntentEvent` (event; `reason` + `due_at`, `trace_id` first, added to `events/channel.hpp` by the phase that publishes it as [ARCHITECTURE § Adding an interaction](../docs/ARCHITECTURE.md#domain-boundaries) prescribes), `SendMessageCommand` (command); the LLM call is a query on `ILLMClient`.
- **Tables**: `mood_state`, in `db_data/memory.sqlite3` (§ Schema of [mvp_beta1.md](mvp_beta1.md)); the versioned personality profile and approved examples tables are added through the next migration.

```sql
CREATE TABLE mood_state (
  chat_id INTEGER PRIMARY KEY,
  valence REAL NOT NULL,
  arousal REAL NOT NULL,
  energy REAL NOT NULL,
  updated_at TEXT NOT NULL
);
```
- **Metrics/tests**: policy boundary tests for cooldown, quiet hours, budgets, mood clamping, redaction, and duplicate suppression.

## Success Criteria

- [ ] Bot writes first on an approved schedule or trigger.
- [ ] Bot shows bounded emotional variation in replies.
- [ ] Bot speaks in the approved owner-derived style.
- [ ] Emotional state updates in real time and persists safely.
- [ ] Proactive messages obey cooldown, daily budget, quiet hours, and duplicate checks.
- [ ] Bot asks questions and shows interest without becoming spammy.
