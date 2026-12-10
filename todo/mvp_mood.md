# MVP Mood

## Goal

The bot has a mood that colours what she says and persists, so the same message can get a warmer or cooler answer without the model inventing an emotion from nothing.

## Scope

- A bounded emotional state per chat.
- Deterministic updates from accepted messages and bounded suggestions from the model.
- A short style guidance section in the prompt.

## Modules

### Mood engine

- `IMoodEngine` in `brain/src/character/`: `state(chat_id)`, `update(chat_id, MoodSignal)`, `MoodState{valence -1..1, arousal 0..1, energy 0..1}` with labels `sad`, `neutral` and `happy`. The seam is Brain's own, so it stays in the domain; the files live in the `character/` ladder directory.
- One update per accepted user message, at most: the engine clamps every delta and persists the transition.
- The model may propose a delta through one extra bounded schema-constrained call after the reply (`GenerateRequest.response_schema`, the same vehicle Facts uses), so it never delays the reply and the reply itself stays free text; the engine validates and clamps the delta, so the model never writes state directly.
- The state is loaded on first use and persists in `mood_state` (§ Schema), in the memory database.

### Prompt

- The builder gains a short mood guidance section: one label and at most three style instructions, 300 tokens.
- The approved style examples carry a mood tag; task 127 picks the examples that match the current label before the
  section fills, so the voice anchor moves with the tone without a second embedding call.
- Mood colours style only — it cannot override user intent, safety, facts or the personality profile.

## Observability

- Add `mood_updates_total{label}` and `mood_state_load_total`.
- Add `MOOD_STATE_INVALID`.
- Log the transition reason and the label, never the message text.

## Technical Decisions

1. A small continuous model rather than a large emotion taxonomy: explainable, persistable and enough to shape style.
2. Updates are deterministic after clamping; the same message twice produces the same state twice.
3. A missing row is the neutral baseline with the energy the engine defines, never an error.
4. The state is per chat: one contact's conversation does not change the husband's mood.

## Target Modules & Interfaces

- **Mood**: `IMoodEngine`, `MoodState`, `MoodSignal` in `brain/src/character/`.
- **LLM**: one extra bounded schema-constrained call (`GenerateRequest.response_schema`) for the delta — never the reply, which carries tools and no schema.
- **Tables**: `mood_state`.
- **Metrics/tests**: clamping at every bound, persistence, one update per message, label selection, prompt guidance bound.

## Schema

Added to `state.sqlite3` ([Memory § Schema](../docs/MEMORY.md#schema)) by this phase's migration.

```sql
CREATE TABLE mood_state (
  chat_id INTEGER PRIMARY KEY,
  valence REAL NOT NULL,
  arousal REAL NOT NULL,
  energy REAL NOT NULL,
  updated_at TEXT NOT NULL
);
```

## Success Criteria

- [ ] The bot shows bounded emotional variation in replies.
- [ ] The state updates in real time and survives a restart.
- [ ] A model-proposed delta cannot leave the allowed range.
- [ ] Mood never overrides facts, safety or the approved personality.
