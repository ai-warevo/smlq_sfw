# MVP Beta 1 — Memory + Search

## Goal

The bot remembers conversations between sessions, imports Telegram history, and retrieves relevant information for personalized prompts. This phase turns the Alpha 2 stateless reply path into a durable memory path.

## Scope

- Conversation history and user facts persisted in SQLite.
- Incremental Telegram JSON import with idempotent checkpoints.
- Semantic search through stored history using llama.cpp embeddings and cosine similarity.
- Global and in-chat search with bounded prompt context.

## Modules

### Memory

- Implement `IMemoryStore` over SQLite 3.45+ with WAL, foreign keys, `busy_timeout=5000`, and one writer transaction at a time.
- Store `conversation_messages`, `facts`, `embeddings`, and `import_cursor` as defined in § Schema.
- Provide add/read/update/delete operations, newest-message queries, fact upsert, and retention cleanup.
- Keep the store interface independent of SQLite so PostgreSQL 16 + pgvector remains a later migration seam.

### Historical Ingestion

- Parse Telegram JSON exports, normalize timestamps to UTC, and commit batches of 500.
- Use file hash plus `(source_chat_id, source_message_id)` uniqueness for idempotency.
- Advance `import_cursor` only after a batch commits; queue embedding work after message persistence.
- Extract facts only from configured owner-approved sources.

### Semantic Router

- Request 768-dimensional embeddings from llama.cpp `/v1/embeddings` using the pinned `nomic-embed-text-v1.5` GGUF model.
- Store float32 vectors as SQLite BLOBs and validate dimension/model before comparison.
- Compute cosine similarity in the application over a bounded candidate set, return top 8 from top 32 candidates, and include source message ids.

### Search

- Telegram history search stays behind `IChannel` using the pinned TDLib version's generated search functions; global and in-chat semantic history search is implemented by `IMemoryStore`/`ISemanticRouter`.
- Application memory search supports global and `chat_id`-restricted semantic queries.
- Prompt Builder selects semantic results plus the newest 24 messages without exceeding its token budget.

### Prompt Builder

- Add facts, recent messages, and semantic excerpts to the reply path's prompt, which today is the system text plus the message ([ARCHITECTURE § Event Flow](../docs/ARCHITECTURE.md#event-flow)): this phase builds its bounded recent-context window, deferred from Alpha 2 because nothing persisted a conversation yet.
- Record selected ids, embedding model, result scores, and whether truncation occurred.
- Answer a coalesced burst as one reply: `HandlerRunner` (task 014, `RULE-BRAIN-02`) delivers a chat's waiting batch message by message, so a husband who sends three messages while the bot is busy gets three replies today. With the recent-context window in place, the Prompt Builder answers the batch's last message and keeps the earlier ones as context — one reply, one presence pause.

## Observability

- Preserve the Alpha 1 trace/error/log fields, the LLM log lines (trace, status or code, attempt, token counts) and the Alpha 2 `llm_*` metrics ([RUNTIME.md](../docs/RUNTIME.md#health-endpoint)); the `embed` calls this phase adds get their own series.
- Add `memory_save_total`, `memory_read_total`, `memory_delete_total`, `memory_search_latency_seconds`, `sqlite_errors_total`, `embedding_requests_total`, and `history_import_records_total`.
- Add `MEMORY_DB_BUSY`, `MEMORY_SCHEMA_ERROR`, `MEMORY_IMPORT_INVALID`, and `EMBEDDING_DIMENSION_MISMATCH` codes.
- Log import source/file hash and batch counts, never message text or user ids at info level.

## Technical Decisions

1. SQLite is the MVP store because it is durable, local, backup-friendly, and avoids a database container. `IMemoryStore` prevents storage choice from leaking into Brain.
2. Do not depend on an unverified SQLite vector extension. Application-side cosine search is acceptable for the MVP dataset; migrate to pgvector HNSW only when the scaling trigger is reached.
3. Retain raw messages for 365 days by default, facts until deleted, and embeddings with their model/dimension metadata. A configured lower TTL is applied by a nightly job.
4. Embeddings are generated asynchronously after a successful message transaction. A failed embedding never rolls back the original conversation record.
5. Import is idempotent by unique source chat/message ids and cursor hash. Malformed records are counted and quarantined with their source key.
6. Semantic context is capped at top 8 results and 2,200 tokens in the shared 8,192-token context. Whole messages are truncated from the oldest end.
7. Telegram API searches remain behind `IChannel`; Brain does not call TDLib functions directly.
8. The 8,192-token context is allocated as Alpha 2 planned it: system/personality 1,200, current message 800, recent context 2,000, task instructions 700, output reserve 1,100 (`max_tokens` is 1024 today, [ARCHITECTURE § Event Flow](../docs/ARCHITECTURE.md#event-flow)); the memory budget is what remains.

## Target Modules & Interfaces

- **Memory**: `IMemoryStore`, `ISemanticRouter`, `IHistoryImporter`, `MemoryMessage`, `UserFact`, `SearchHit`.
- **LLM**: `ILLMClient::embed`, `EmbeddingRequest`, `EmbeddingResponse`.
- **Events**: `HistoryImportedEvent`, `MemoryErrorEvent`. Memory search is a query on `IMemoryStore` ([ARCHITECTURE § Domain Boundaries](../docs/ARCHITECTURE.md#domain-boundaries)), not a bus round trip.
- **Brain**: `IPromptBuilder`, introduced by this phase — nothing builds a prompt today beyond `LlmHandler`'s inline system text plus message — with facts, recent and semantic sections.
- **Tables**: `conversation_messages`, `facts`, `embeddings`, `import_cursor`; indexes and constraints are in § Schema.
- **Metrics**: memory operation counters, search latency, SQLite errors, import records, and Alpha metrics.
- **Tests**: SQLite migration/schema tests, idempotent import, cosine ranking, dimension rejection, retention, and token-budget truncation.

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
  embedding BLOB,
  embedding_dim INTEGER,
  source TEXT NOT NULL DEFAULT 'live',
  UNIQUE(chat_id, message_id)
);
CREATE INDEX conversation_messages_chat_time
  ON conversation_messages(chat_id, created_at DESC);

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

CREATE TABLE embeddings (
  message_row_id INTEGER PRIMARY KEY REFERENCES conversation_messages(id) ON DELETE CASCADE,
  model TEXT NOT NULL,
  dimension INTEGER NOT NULL CHECK(dimension = 768),
  vector BLOB NOT NULL,
  created_at TEXT NOT NULL
);

CREATE TABLE import_cursor (
  source TEXT PRIMARY KEY,
  file_hash TEXT NOT NULL,
  last_record_key TEXT,
  updated_at TEXT NOT NULL
);
```

## Success Criteria

- [ ] Bot saves conversation history and facts.
- [ ] History persists across restart.
- [ ] Bot finds similar dialogues from the past.
- [ ] Bot uses relevant history for personalized replies without exceeding context limits.
- [ ] Telegram JSON import works incrementally and can be safely rerun.
- [ ] Global and in-chat memory search return relevant ranked results.
- [ ] SQLite errors, import failures, and embedding failures remain observable and do not crash the process.
