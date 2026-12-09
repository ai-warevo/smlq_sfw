# Memory

The bot's durable conversation: every accepted message and every delivered reply is stored, and the next reply is
built from a bounded recent window instead of the system text plus one message. This page is the lasting home of the
decisions the Memory phase made; the flow itself is [ARCHITECTURE § Event Flow](ARCHITECTURE.md#event-flow) and the
business rules are catalogued as `RULE-MEMORY-*` in [DOMAIN_RULES.md](DOMAIN_RULES.md).

## The database

One SQLite file, `storage.path` in `config.json`:

| Setting | Default | Meaning |
|---|---|---|
| `storage.path` | `/var/lib/smlq/db/state.sqlite3` | The one database file. Compose mounts the `db_data` volume at `/var/lib/smlq/db`, so a backup and a restore stay one file. |
| `storage.retention_days` | `365` | Raw messages kept, by their own Telegram date; the nightly cleanup deletes what is older. |

`lib/infra/storage` owns the file; `core::IMemoryStore` is the seam Brain reads through, so the database choice never
reaches a domain. The parent directory is created owner-only (`platform::ensure_private_directory`): the file holds
the conversation in clear text, and a 0700 directory is what keeps it private on the volume. The connection is
configured once: WAL (a reader never blocks the writer), foreign keys, `busy_timeout=5000`, and one statement at a
time behind a mutex, so one writer transaction is open at a time. The read surface is `IMemoryStore::recent` (newest
first) and the write surface is `IMemoryStore::save` (idempotent) plus `remove_older_than` for retention.

**Migrations.** `PRAGMA user_version` counts the migrations that ran; the statements live in
`lib/infra/storage/src/migrations.cpp`, one entry per phase, each applied in its own transaction. An entry is
appended, never edited: a shipped file already ran the earlier ones. A file whose version is past this build's list
is refused with `memory_schema_error`, never written. Later phases append their tables the same way — Recall
`embeddings`, Facts `facts`, History import `import_cursor`, Mood `mood_state`, Personality its two tables, Web
`web_documents`, Contacts the audit and confirmation tables.

## Schema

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

- `message_id` is Telegram's own id in both directions. A reply's id exists only in the send outcome, so the channel
  publishes `MessageSentEvent` from it and the app's `MemoryWriter` stores it; Brain never invents one.
- `created_at` is the message's own date (TDLib's `date_`, UTC) as `YYYY-MM-DDTHH:MM:SSZ`, whole seconds. It is the
  ordering and retention key; the fixed width is what makes the TEXT comparison and the index work.
- `direction` is `in` for an accepted message and `out` for a delivered reply; a failed send is not stored.
- `source` is `live` for what this process saw; History import will write `imported`.
- `UNIQUE(chat_id, message_id)` is the deduplication: a redelivered message after a restart keeps one row.

## Retention

`storage.retention_days` of raw messages are kept; the app's `RetentionJob` sleeps to the next **local 03:00** and
calls `remove_older_than(now - retention_days)`, then repeats until the run is cancelled. The clock, the calendar and
the sleeper are injected: `platform::local_calendar` / `platform::local_time_to_unix` are the host's own time zone
(libc++ 22 exposes no `std::chrono` time-zone database), `std::chrono::system_clock` is the clock, and `async_sleep`
is the sleeper. A host whose zone cannot be resolved schedules the next attempt a day out rather than running at a
wrong hour. Facts, embeddings and later tables keep their own retention; this job deletes raw messages only.

## Prompt

The reply prompt is the **system/personality text**, the **newest stored window** of the chat and the **current
message**, built by `brain::BudgetPromptBuilder` behind `brain::IPromptBuilder`. The handler reads the store and hands
the builder the window and the burst, so the builder is pure: no I/O, one deterministic answer. The window is the
newest 24 messages (`recent_message_limit`) and is cut **oldest first, by whole messages**; a message that does not
fit is dropped whole, never cut mid-sentence, and the drop is recorded in the prompt record along with the ids that
were selected and the token estimate.

### Prompt budget

One table, owned by the builder and read by every later phase that adds a section (the phase order is the
[Roadmap](ROADMAP.md#planned-phases)). The fixed parts are always paid;
the optional sections are ceilings, included in priority order until what is left is spent — each whole or dropped
whole, and the drop is recorded.

| Section | Cap (tokens) | Priority |
|---|---:|---|
| System and personality | 1,200 | fixed |
| Current message | 800 | fixed |
| Task instructions | 700 | fixed |
| Output reserve (`max_tokens`) | 1,100 | fixed |
| Recent context (Memory) | 2,000 | 1 |
| Tool results (Tools) | 1,000 | 2 |
| Memory excerpts (Recall) | 2,200 | 3 |
| Facts (Facts) | 600 | 4 |
| Web documents (Web) | 2,000 | 5 |
| Personality examples (Personality) | 800 | 6 |
| Mood guidance (Mood) | 300 | 7 |

The 8,192-token context (the Compose model server's) leaves 4,392 for the optional sections after the fixed 3,800;
the caps add up to more than that on purpose — a phase states its ceiling and the builder decides what fits. A later
phase that needs a larger cap changes this table in the same change that adds the section, never by adding a second
budget. The numbers are pinned by `test_prompt.cpp`, so the page and the code move together.

The token estimate is `ceil(bytes / 3)`: no tokenizer runs in this process, and the number must over-count rather
than under-count (English is ~4 bytes/token, Russian ~6). It is a deliberate ceiling — `ponytail:` on the estimate
names the upgrade. The current message keeps its tail at its cap (the ask), the system text keeps its head (the
persona), and both cuts are recorded.

### One reply per burst

`HandlerRunner` hands a chat's waiting batch to the handler **once**, in `message_id` order (`RULE-BRAIN-02`).
`LlmHandler` answers the batch's last message and keeps the earlier ones as context: one typing indicator, one
presence pause, one generation, one reply. The stored window is deduplicated against the burst, so a message the
writer already saved does not appear twice.

## Failures

- A database this build cannot open or migrate fails the start with `Critical` and exit code 3 — the operator's
  path problem is not a half-running bot.
- At runtime every store call returns `std::expected` and is logged at `Error` before it is returned. A failed write
  is one line and one counter and never drops a reply; a failed read answers from the system text and the burst.
- Codes: `memory_db_busy` (402, SQLite busy/locked), `memory_schema_error` (403, open/migrate/corrupt/a row this
  store did not write), `storage_query_fail` (401, any other statement failure), `storage_unavailable` (400, the file
  cannot be opened at startup).
- `MemoryWriter` is an ordinary bus consumer, not a Brain handler: a message Brain's lane caps still reaches the
  store, and the reply lane's `brain_waiting_chats` gauge stays its own.

## Observability

- `memory_save_total{status="ok|error"}`, `memory_read_total{status="ok|error"}`,
  `memory_delete_total{status="ok|error"}` — one per store call.
- `sqlite_errors_total{kind="busy|schema|query"}` — one per SQLite refusal, the same event as its `Error` line.
- The prompt record is one `Debug` line (message count, selected ids, estimate, the three cut flags). Message text is
  never logged, and no chat or user id becomes a metric label.
- The retention result is one `Info` line with the removed count.

## Tests

`lib/infra/storage/tests/storage_test.cpp` pins the migration, dedupe, newest window, retention and the date text;
`lib/domains/brain/tests/test_prompt.cpp` the budget, the estimator and every cut; `test_llm.cpp` the one reply per
burst and the read-failure path; `app/tests/test_memory_writer.cpp` the two directions and the failed write;
`app/tests/test_retention.cpp` the next local 03:00 and the cutoff; `channel_tg/tests/test_outbound.cpp` the sent fact
and its real id; `platform_test.cpp` the local calendar round-trip; `config_validation_test.cpp` the two settings.
