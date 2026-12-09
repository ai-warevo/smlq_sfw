# MVP Personality

## Goal

The bot speaks in an approved, versioned style instead of a single static system prompt, and writes like a person typing — small, deliberate imperfections included.

## Scope

- A versioned personality profile with approved style examples.
- Redaction before anything reaches storage or the prompt.
- A personality section in the reply prompt.
- Human typos on the way out.

## Modules

### Personality profile

- `IPersonalityEngine` in `brain/src/character/` — `system_prompt()`, `style_examples()`, `ProfileVersion` — implemented over the memory store, so Brain reads a version, never edits one. The seam is Brain's own (one implementation, one consumer), so it stays in the domain and never widens `core`; the files live in the `character/` ladder directory inserted before `handlers/` in `lib/domains/brain/CMakeLists.txt`.
- A profile is a versioned data record (`personality_profile`, § Schema) with its approved examples (`personality_example`); a new version requires explicit approval and a rebuild of the examples.
- Sources are owner-opted-in exports or manually approved text; phone numbers, tokens and third-party private content are redacted before storage, not only before the prompt.

### Prompt

- The builder gains the personality section: at most five style examples and 800 tokens inside the shared budget.
- The section states style only; mood, facts and memory are their own sections from their own phases.

### Human typos

- `brain/src/reply_style.cpp`: a 2 % adjacent-character swap and a 2 % keyboard-neighbour substitution, Unicode code points, RU and EN layouts, injected RNG, never inside a URL token.
- `brain.typos_enabled` (true) turns both off at once; the probabilities are fixed, not settings.

## Observability

- Add `personality_profile_load_total{version}` and `personality_redaction_total`.
- Add `PERSONALITY_DATA_UNAVAILABLE`.
- Log the profile version, never the example text.

## Technical Decisions

1. Personality is a versioned data record, not a self-modifying prompt: a change is an approval, not a drift.
2. Redaction runs before storage; a prompt that cannot read the corpus falls back to `llm.system_prompt`.
3. Typos are output texture: they never touch incoming text, identifiers or URLs, and one setting disables them.

## Target Modules & Interfaces

- **Personality**: `IPersonalityEngine`, `ProfileVersion`, `StyleExample` in `brain/src/character/`.
- **Config**: `brain.typos_enabled` (true).
- **Tables**: `personality_profile`, `personality_example`.
- **Metrics/tests**: profile version load, redaction before storage, example budget, typo Unicode and URL exclusion.

## Schema

Added to `state.sqlite3` ([Memory § Schema](../docs/MEMORY.md#schema)) by this phase's migration.

```sql
CREATE TABLE personality_profile (
  version INTEGER PRIMARY KEY,
  system_prompt TEXT NOT NULL,
  approved_at TEXT NOT NULL
);
CREATE TABLE personality_example (
  id INTEGER PRIMARY KEY,
  version INTEGER NOT NULL REFERENCES personality_profile(version),
  text TEXT NOT NULL
);
```

## Success Criteria

- [ ] The bot speaks in the approved, owner-derived style.
- [ ] A new profile version is explicit and auditable.
- [ ] Private data is redacted before it reaches storage or the prompt.
- [ ] Typo simulation is bounded, Unicode-correct and can be switched off.
