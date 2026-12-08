# MVP Memory

## Goal

The bot remembers the conversation: every accepted message and every reply is stored, and the next reply is built from a bounded recent window instead of the system text plus one message. This phase turns the Alpha 2 stateless reply path into a durable one.

## Scope

- A durable store for conversation records.
- A prompt builder with the bounded recent-context window.
- One reply per burst instead of one per message.

## Modules

### Memory store

- `IMemoryStore` in `core/storage/`, implemented in `lib/infra/storage` over SQLite 3.45+ with WAL, foreign keys, `busy_timeout=5000` and one writer transaction at a time.
- `conversation_messages` (§ Schema), with add, read and newest-window queries and retention cleanup.
- Migrations through `PRAGMA user_version`; each later phase adds its own migration.
- The interface stays independent of SQLite so PostgreSQL 16 + pgvector remains a later migration seam.

### Prompt builder

- `IPromptBuilder` in `brain/include/brain/` — introduced by this phase, because nothing builds a prompt today beyond `LlmHandler`'s inline system text plus the message ([ARCHITECTURE § Event Flow](../docs/ARCHITECTURE.md#event-flow)). The prompt shape is Brain's own decision and only Brain consumes the seam, so it lives in the domain's public include; `core` keeps the contracts that cross a boundary.
- The prompt is system/personality, the newest 24 messages of the chat and the current message, inside the 8,192-token context ([DOCKER § Profiles](../docs/DOCKER.md#profiles)).
- The builder owns the one budget table (§ Prompt budget); every later phase takes its section's cap from it instead of adding a second budget, and a section with no room is dropped whole rather than cut mid-sentence.
- Record which message ids were selected and whether truncation occurred.

### One reply per burst

- `HandlerRunner` delivers a chat's waiting batch message by message (`RULE-BRAIN-02`), so the husband who sends three messages while the bot is busy gets three replies today. With the recent window in place, the builder answers the batch's last message and keeps the earlier ones as context — one reply, one presence pause.

## Prompt budget

One table, owned here and read by every later phase that adds a section. The fixed parts are always paid; the
optional sections are ceilings, and the builder includes them in priority order until what is left is spent — each
whole or dropped whole, and the drop is recorded in the prompt record.

| Section | Cap (tokens) | Priority |
|---|---:|---|
| System and personality | 1,200 | fixed |
| Current message | 800 | fixed |
| Task instructions | 700 | fixed |
| Output reserve (`max_tokens`) | 1,100 | fixed |
| Recent context (this phase) | 2,000 | 1 |
| Tool results ([Tools](mvp_tools.md)) | 1,000 | 2 |
| Memory excerpts ([Recall](mvp_recall.md)) | 2,200 | 3 |
| Facts ([Facts](mvp_facts.md)) | 600 | 4 |
| Web documents ([Web](mvp_web.md)) | 2,000 | 5 |
| Personality examples ([Personality](mvp_personality.md)) | 800 | 6 |
| Mood guidance ([Mood](mvp_mood.md)) | 300 | 7 |

The 8,192-token context leaves 4,392 for the optional sections after the fixed 3,800; the caps add up to more than
that on purpose — a phase states its ceiling and the builder decides what fits. A later phase that needs a larger cap
changes this table in the same change that adds the section, never by adding a second budget.

## Observability

- Preserve the Alpha 1 trace/error/log fields and the Alpha 2 `llm_*` metrics ([RUNTIME § Health endpoint](../docs/RUNTIME.md#health-endpoint)).
- Add `memory_save_total`, `memory_read_total`, `memory_delete_total` and `sqlite_errors_total`.
- Add `MEMORY_DB_BUSY` and `MEMORY_SCHEMA_ERROR` codes.
- Never log message text or user ids at info level.

## Technical Decisions

1. SQLite is the MVP store: durable, local, backup-friendly, and no database container. `IMemoryStore` keeps the storage choice out of Brain.
2. A failed write never drops the reply: the reply is published, the failure is one `Error` line and one `sqlite_errors_total` increment.
3. Retention: raw messages for 365 days by default, removed by a nightly cleanup at 03:00 local on the injected clock.
4. One database file, `db_data/state.sqlite3` (the Compose `db_data` volume at `/var/lib/smlq/db`), is owned by `lib/infra/storage`; every later phase adds its tables through the next numbered migration, so a backup and a restore stay one file.
5. The builder never exceeds the budget: the window is cut by whole messages, oldest first, and the cut is recorded.

## Target Modules & Interfaces

- **Memory**: `IMemoryStore`, `MemoryMessage`.
- **Brain**: `IPromptBuilder` (brain's public include), with system, recent and current sections.
- **Tables**: `conversation_messages`.
- **Metrics/tests**: newest-window ordering, retention cleanup, token-budget truncation, one reply per batch, migration from an empty database.

## Schema

`db_data/state.sqlite3` (the Compose `db_data` volume, mounted at `/var/lib/smlq/db`), owned by `lib/infra/storage`, migrations through `PRAGMA user_version` — one numbered migration per phase. This phase creates `conversation_messages`; [Recall](mvp_recall.md) adds `embeddings`, [Facts](mvp_facts.md) `facts`, [History import](mvp_history_import.md) `import_cursor`, [Mood](mvp_mood.md) `mood_state`, [Personality](mvp_personality.md) its two tables, [Web](mvp_web.md) `web_documents`, and [Contacts](mvp_contacts.md) the audit and confirmation tables.

```sql
CREATE TABLE conversation_messages (
  id INTEGER PRIMARY KEY,
  chat_id INTEGER NOT NULL,
  message_id INTEGER NOT NULL,
  sender_user_id INTEGER NOT NULL,
  direction TEXT NOT NULL CHECK (direction IN ('in','out')),
  text TEXT NOT NULL,
  created_at TEXT NOT NULL,
  source TEXT NOT NULL DEFAULT 'live',
  UNIQUE(chat_id, message_id)
);
CREATE INDEX conversation_messages_chat_time
  ON conversation_messages(chat_id, created_at DESC);
```

## Success Criteria

- [ ] The bot saves conversation history and remembers it across a restart.
- [ ] A reply is built from a bounded recent window and never exceeds the context budget.
- [ ] A burst of messages gets one reply.
- [ ] A SQLite failure is observable and does not crash the process or drop the reply.
