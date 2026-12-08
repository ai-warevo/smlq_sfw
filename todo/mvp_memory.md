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

- `IPromptBuilder` in `core` — introduced by this phase, because nothing builds a prompt today beyond `LlmHandler`'s inline system text plus the message ([ARCHITECTURE § Event Flow](../docs/ARCHITECTURE.md#event-flow)).
- The prompt is system/personality, the newest 24 messages of the chat and the current message, inside the 8,192-token context ([DOCKER § Profiles](../docs/DOCKER.md#profiles)).
- Budget as Alpha 2 planned it: system/personality 1,200, current message 800, recent context 2,000, task instructions 700, output reserve 1,100; whole messages are truncated from the oldest end.
- Record which message ids were selected and whether truncation occurred.

### One reply per burst

- `HandlerRunner` delivers a chat's waiting batch message by message (`RULE-BRAIN-02`), so the husband who sends three messages while the bot is busy gets three replies today. With the recent window in place, the builder answers the batch's last message and keeps the earlier ones as context — one reply, one presence pause.

## Observability

- Preserve the Alpha 1 trace/error/log fields and the Alpha 2 `llm_*` metrics ([RUNTIME § Health endpoint](../docs/RUNTIME.md#health-endpoint)).
- Add `memory_save_total`, `memory_read_total`, `memory_delete_total` and `sqlite_errors_total`.
- Add `MEMORY_DB_BUSY` and `MEMORY_SCHEMA_ERROR` codes.
- Never log message text or user ids at info level.

## Technical Decisions

1. SQLite is the MVP store: durable, local, backup-friendly, and no database container. `IMemoryStore` keeps the storage choice out of Brain.
2. A failed write never drops the reply: the reply is published, the failure is one `Error` line and one `sqlite_errors_total` increment.
3. Retention: raw messages for 365 days by default, removed by a nightly cleanup at 03:00 local on the injected clock.
4. The store lives in `db_data/memory.sqlite3` — the Compose `db_data` volume at `/var/lib/smlq/db`.
5. The builder never exceeds the budget: the window is cut by whole messages, oldest first, and the cut is recorded.

## Target Modules & Interfaces

- **Memory**: `IMemoryStore`, `MemoryMessage`.
- **Brain**: `IPromptBuilder`, with system, recent and current sections.
- **Tables**: `conversation_messages`.
- **Metrics/tests**: newest-window ordering, retention cleanup, token-budget truncation, one reply per batch, migration from an empty database.

## Schema

`db_data/memory.sqlite3` (the Compose `db_data` volume, mounted at `/var/lib/smlq/db`), migrations through `PRAGMA user_version`.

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
