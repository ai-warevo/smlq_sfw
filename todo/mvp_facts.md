# MVP Facts

## Goal

The bot remembers stable facts about the husband — preferences, plans, commitments — and uses them in later replies, so she knows him instead of only the conversation.

## Scope

- A durable fact store with confidence and provenance.
- Extraction from owner-approved sources only.
- A bounded facts section in the reply prompt.

## Modules

### Fact store

- `facts` table (§ Schema), with `IMemoryStore::upsert_fact` / `facts_for` — the memory interface grows with the phase that reads it.
- A fact is one `(chat_id, key)` row: a new value updates the row and its confidence instead of adding a duplicate.
- Retention until deleted; an expired commitment can be cleared by the same upsert.

### Extraction

- One extra bounded call on the reply client after a reply is sent, with the strict schema `{facts: [{key, value, confidence}]}` in `GenerateRequest.response_schema` (no tools, its own `response_format`) — at most three facts per message, `key` and `value` bounded, `confidence` in 0..1; the handler parses and range-checks the JSON the adapter returns.
- Only the husband's chat by default; `facts.extract_contacts` (false) is the explicit opt-in for contacts.
- A malformed extraction is one `Warn` and one `facts_rejected_total` increment; it never touches the reply.

### Prompt

- The builder gains a "what you know about him" section: at most 20 facts, key and value, 600 tokens inside the shared budget.
- Only facts at or above `facts.min_confidence` (0.6) are used; the rest stay stored.

## Observability

- Add `facts_written_total`, `facts_rejected_total` and `facts_used_total`.
- Add `FACT_CONFIDENCE_INVALID`.
- Log the fact key at Debug, never the value.

## Technical Decisions

1. A fact is a key with a value and a confidence, not free text: it is explainable, diffable and bounded in the prompt.
2. The extraction is one extra LLM call with the same client, timeout and retry policy as the reply; it never blocks the reply.
3. Contacts produce no facts by default — a contact's message is not the husband's memory.
4. A lower-confidence extraction does not overwrite a higher-confidence fact for the same key.

## Target Modules & Interfaces

- **Memory**: `IMemoryStore::upsert_fact`, `IMemoryStore::facts_for`, `UserFact`.
- **Config**: `facts.enabled` (true), `facts.extract_contacts` (false), `facts.min_confidence` (0.6).
- **Tables**: `facts`.
- **Metrics/tests**: upsert and uniqueness, confidence bounds, contact exclusion, extraction schema rejection, prompt section bound.

## Schema

Added to `state.sqlite3` ([Memory § Schema](../docs/MEMORY.md#schema)) by this phase's migration.

```sql
CREATE TABLE facts (
  id INTEGER PRIMARY KEY,
  chat_id INTEGER NOT NULL,
  key TEXT NOT NULL,
  value TEXT NOT NULL,
  confidence REAL NOT NULL CHECK(confidence >= 0 AND confidence <= 1),
  source_message_id INTEGER,
  updated_at TEXT NOT NULL,
  UNIQUE(chat_id, key)
);
```

## Success Criteria

- [ ] The bot recalls a stable fact in a later session.
- [ ] A contact's message produces no facts.
- [ ] A fact below the confidence floor is stored but not used.
- [ ] A malformed extraction is observable and never breaks a reply.
