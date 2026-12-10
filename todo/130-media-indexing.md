# 130 — core,storage,app,brain: a transcript or description is stored and searchable

**Status: decided, not implemented.**

## Why

A voice note is transcribed and a photo described for the turn that answers them, but the stored message's text is
empty and no embedding follows, so recall can never reach them again. [MEMORY § Recall](../docs/MEMORY.md#recall)
only searches embedded messages; this task stores the normalized text beside its message and embeds it, without
putting the transcript on the reply's critical path.

## Acceptance Criteria

1. `core/storage/memory_store.hpp` gains `enum class MessageKind : std::uint8_t {text, voice, image, sticker,
   video_note}` and `MemoryMessage.kind` (default `text`). The next free migration adds
   `kind TEXT NOT NULL DEFAULT 'text'` to `conversation_messages`, and its `down` drops the column.
2. `IMemoryStore::attach_media_text(TraceId, MemoryMessage)` upserts the row's text and kind by
   `(chat_id, message_id)`: it updates the placeholder the message subscription already stored, or inserts the row
   when the event won the race with that subscription (the event carries the sender and the message's own date, and
   the direction is incoming, the source live). Every implementation and test fake is updated, and every read
   (`recent`, `similar_messages`, `context_around`) selects the kind; a stored kind this build does not know is
   `memory_schema_error`, like an unparseable date.
3. A new `core/events/memory.hpp` declares `MediaTextEvent{TraceId trace_id; ChatId chat_id; MessageId message_id;
   UserId sender_user_id; Timestamp received_at; MessageKind kind; std::string text}` with
   `static_assert(events::HasTraceFirst<MediaTextEvent>)`; the two subscriptions are unordered, which is why the
   attach is an upsert and not an update.
4. `app::wiring::MemoryWriter` subscribes to `MediaTextEvent`: it calls `attach_media_text`, then embeds the text
   through the same `attach_embedding` helper the message subscriptions use and saves the vector. The original save
   of an empty-text message (the media placeholder) skips its embedding with no Warn — the event is the embedding's
   real input. A failed attach or embed is one `Warn`; the message stays stored and the reply is never involved.
5. `BudgetPromptBuilder` renders a stored history message and each recall frame message with the fixed provenance
   prefix per kind — `[voice note] `, `[photo] `, `[sticker] `, `[video note] ` — and leaves a text message's
   rendering byte-identical to today. The current message's typed field stays tasks 096/099's.
6. `RULE-MEMORY-01`/`05` in `scripts/gen_domain_rules.py` state that a media message's normalized text is stored and
   recallable; the pinned cases stay green and new cases carry the tag.
7. `docs/MEMORY.md` § Schema/§ Recall and [ARCHITECTURE § Event Flow](../docs/ARCHITECTURE.md#event-flow) describe the
   column, the event and the prefixes.
8. Tests: the writer's attach-then-embed order, the empty-text skip and a failed attach; the store's round trip, the
   no-op and the unknown-kind refusal; the builder prefixes; the migration and its `down`; chat scope; the
   retention cascade.
9. `make test PRESET=gcc-15-debug` passes; `make asan && make tsan` passes.
10. `make local-gate PRESET=clang-22-libcxx-debug` → `GATE PASSED`.
11. One commit: `feat(core,storage,app,brain): a transcript or description is stored and searchable`, deleting this
    task file.
12. This task does not close the Hearing or Seeing phase; tasks 096 and 099 do.

## Files

1. `lib/core/include/core/storage/memory_store.hpp`.
2. `lib/core/include/core/events/memory.hpp` (new).
3. The migration, `lib/infra/storage/src/sqlite_memory_store.{hpp,cpp}`.
4. `app/src/wiring/memory_writer.{hpp,cpp}`, `app/tests/test_memory_writer.cpp`.
5. `lib/domains/brain/include/brain/prompt_builder.hpp`,
   `lib/domains/brain/src/prompt/budget_prompt_builder.cpp`.
6. Every `IMemoryStore` fake, the storage/prompt/writer tests.
7. `scripts/gen_domain_rules.py`, `docs/DOMAIN_RULES.md`, `docs/MEMORY.md`, `docs/ARCHITECTURE.md`.
8. `todo/096-hearing-prompt.md`, `todo/099-seeing-prompt.md` (they publish the event; dependency only).

## Dependencies

- After 095 (the HTTP transport and the transcriber seam), before 096. Seeing's 099 reuses the same seam later.

## Out of scope

- Re-embedding media messages already stored: only the messages that arrive after this task get the text.
- Describing a contact's media: the filters of tasks 097/099 still decide that.
- A transcript archive separate from the message row: the message is the unit retention and recall already know.
