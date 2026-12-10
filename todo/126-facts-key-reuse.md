# 126 — brain: the fact extraction sees the facts it already has

**Status: decided, not implemented.**

## Why

`upsert_fact` keys a fact by `(chat_id, key)`, so the same preference stated twice updates one row — but only when the
model picks the same key twice. It wrote `favourite_drink` on Monday and `drink_preference` on Friday, and the store
cannot merge two rows the extraction never compared. The root cause is the extraction's blindness to what is already
stored, not the store.

## Acceptance Criteria

1. Before the extraction call, `TurnPipeline::extract_facts` reads the chat's facts through
   `facts_for(trace, chat_id, 0.0, PromptBudget::facts_limit)` — the floor is 0 because even a weak stored fact names
   the key the next one should reuse. A failed read is one `Warn` and the extraction proceeds without the list; the
   reply is already published, so neither path costs a reply.
2. The request carries the existing facts as one bounded `key: value` block (newest first, at most
   `kExistingFactsChars = 2,000` characters; a fact that does not fit is left out whole) in a second `system`
   message, after the instruction and before the burst. The instruction gains: reuse an existing key when the new
   fact is about the same thing, and use that key for a contradicting value so the store's higher-confidence upsert
   resolves it.
3. The response schema, the three-fact bound, the 64/512-character bounds, the confidence range, the contact
   exclusion, the post-reply order and the refused-answer path are unchanged; no new store method, error code,
   setting or metric.
4. `RULE-MEMORY-06` in `scripts/gen_domain_rules.py` states that the extraction reads the keys it already has and
   reuses them; its pinned cases stay green and one new case carries the tag.
5. `docs/MEMORY.md` § Facts describes the existing-facts block and the reuse instruction.
6. `lib/domains/brain/tests/test_facts.cpp` pins: the stored keys and values reach the extraction request; the
   2,000-character bound drops a fact whole; a failed facts read still extracts; a contact's chat and
   `facts.enabled` false are unchanged; a returned fact with an existing key is one upsert of that key.
7. `make test PRESET=gcc-15-debug` passes.
8. `make local-gate PRESET=clang-22-libcxx-debug` → `GATE PASSED`.
9. One commit: `feat(brain): the fact extraction sees the facts it already has`, deleting this task file.

## Files

1. `lib/domains/brain/src/turn/turn_pipeline.cpp`.
2. `lib/domains/brain/tests/test_facts.cpp`.
3. `scripts/gen_domain_rules.py`, `docs/DOMAIN_RULES.md`, `docs/MEMORY.md`.

## Dependencies

- None: Facts and its store are delivered. Runs after 125 when both touch `turn/turn_pipeline.cpp`.

## Out of scope

- Embedding-based consolidation: cosine similarity cannot tell "likes coffee" from "hates coffee", so a
  similarity-driven replace can destroy a correct fact. The safe half is the key reuse here.
- Renaming or merging keys already stored, or merging across chats.
- Raising the 20-fact read or the 600-token prompt section.
