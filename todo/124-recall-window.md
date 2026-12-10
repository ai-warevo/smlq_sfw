# 124 — storage,brain: a recall hit is read with its dialogue window

**Status: decided, not implemented.**

## Why

A vector search returns one message at a time. `Да, давай, мне понравилось` is true and useless without the question
it answered and the turn after it, so the local model invents the missing context. [MEMORY § Recall](../docs/MEMORY.md#recall)
ranks single messages; this task expands each hit into the contiguous turns around it and formats the result as a
small dialogue.

## Acceptance Criteria

1. `IMemoryStore::context_around(TraceId, ChatId, MessageId, before, after)` returns the anchor message and its
   neighbours of the same chat in chronological order by `(created_at, message_id)`, at most `before + 1 + after`;
   a hit at the oldest or newest boundary returns fewer, and an anchor retention already deleted returns an empty
   vector (not an error). The call is chat-scoped: another chat is never read.
2. `SqliteMemoryStore` implements it with the `(chat_id, created_at)` index; every `IMemoryStore` implementation and
   test fake is updated.
3. `TurnPipeline` expands each hit returned by `similar_messages` with `kRecallWindowBefore = 2` and
   `kRecallWindowAfter = 2` (pinned constants). At most `core::kSearchHits` expansions run per burst; a failed
   expansion keeps the bare hit and logs one `Warn`, never a failed reply.
4. `PromptRequest::excerpts` becomes a sequence of `PromptExcerpt{float score; std::vector<core::MemoryMessage>
   messages;}`; the handler builds one per hit from the store's window and merges frames of the same chat that
   overlap. A frame already covered by the recent window or the burst is skipped, as a single hit is today.
5. `BudgetPromptBuilder` renders each frame chronologically as `user:`/`assistant:` lines under the existing
   `Ранее в этом разговоре:` header, selects frames by anchor score (best first — the score is why the search ran),
   renders the selected ones chronologically, keeps whole frames under the 2,200-token cap, and records the frame
   count and message ids in `PromptRecord`; no message text is logged.
6. `RULE-MEMORY-04`/`05` in `scripts/gen_domain_rules.py`, `docs/MEMORY.md` § Recall/§ Prompt and
   [ARCHITECTURE § Event Flow](../docs/ARCHITECTURE.md#event-flow) state the window; the rule's pinned cases stay
   green and one new case carries the tag.
7. `lib/domains/brain/tests/test_prompt.cpp`, `lib/domains/brain/tests/test_llm.cpp` and
   `lib/infra/storage/tests/storage_test.cpp` pin the behaviour: the store's boundary, chat scope and ordering; the
   builder's merge, formatting, score selection and cap; the handler's failed expansion.
8. `make test PRESET=gcc-15-debug` passes.
9. `make local-gate PRESET=clang-22-libcxx-debug` → `GATE PASSED`.
10. One commit: `feat(storage,brain): a recall hit is read with its dialogue window`, deleting this task file.

## Files

1. `lib/core/include/core/storage/memory_store.hpp` — the new read and `SearchHit` unchanged.
2. `lib/infra/storage/src/sqlite_memory_store.{hpp,cpp}`, `lib/infra/storage/tests/storage_test.cpp`.
3. `lib/domains/brain/include/brain/prompt_builder.hpp`,
   `lib/domains/brain/src/prompt/budget_prompt_builder.cpp`.
4. `lib/domains/brain/src/turn/turn_pipeline.cpp`, `lib/domains/brain/tests/test_prompt.cpp`,
   `lib/domains/brain/tests/test_llm.cpp`.
5. `scripts/gen_domain_rules.py`, `docs/DOMAIN_RULES.md`, `docs/MEMORY.md`, `docs/ARCHITECTURE.md`.

## Dependencies

- None: Recall is delivered. Runs before 125, so the rewritten query feeds the expanded search.

## Out of scope

- Widening `kSearchCandidates` (32) or `kSearchHits` (8): the window is around the hits the ranking already chose.
- Reading Telegram's own history (`IChannelQueries::history_around`): the memory store is the source, and a hit may be
  older than the channel can see.
- A per-frame score other than the anchor's: the anchor is what the search matched.
