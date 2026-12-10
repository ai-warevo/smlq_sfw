# 125 — brain: a short follow-up is rewritten before retrieval

**Status: decided, not implemented.**

## Why

A follow-up like `а как там вчерашнее?` carries its meaning in the conversation, not in the words; the current query
embeds the last three turns joined, which still buries the referent. [MEMORY § Recall](../docs/MEMORY.md#recall)
embeds that text as the query; this task rewrites a short follow-up into a standalone question first, with one
bounded call that fails open to today's query.

## Acceptance Criteria

1. The rewrite runs only when task 123's gate says recall is worthwhile **and** the burst's last message has at most
   `kRewriteMaxWords = 6` words; a longer message uses today's `recall_query_text` unchanged. The word count is a
   pinned constant, not a setting.
2. One `core::llm::GenerateRequest` on the injected `ILLMClient` carries a fixed Russian instruction (rewrite the
   last line as a standalone search query that names what the pronouns point to, answer with the query only), the
   last `kRecallQueryMessages` turns and the burst; its bound is `GenerateBound{5 s, 0 retries}`. The answer is the
   `reply` field, trimmed, surrounding quotes stripped, first line only.
3. An empty answer, one over 300 code points or one with a second non-empty line is refused with one `Warn`; any
   failure (transport, timeout, schema, refusal) falls back to the raw query and the embedding runs on it — a rewrite
   may cost recall quality, never the reply. `query_rewrite_total{status="ok|fallback|skipped"}` counts the outcome
   on `/metrics`.
4. When accepted, the embedding request's input is the rewritten query; the search, the window expansion of task 124
   and the prompt are unchanged. No query text, rewrite or answer reaches a log or a metric label.
5. `RULE-MEMORY-05` in `scripts/gen_domain_rules.py` states that a short follow-up's query may be a rewritten
   standalone question; its pinned cases stay green and one new case carries the tag.
6. `docs/MEMORY.md` § Recall and [ARCHITECTURE § Event Flow](../docs/ARCHITECTURE.md#event-flow) describe the rewrite
   and the fallback.
7. `lib/domains/brain/tests/test_llm.cpp` pins: a short follow-up causes exactly one rewrite before the embed and the
   embed input is the rewrite; a failed, empty, over-long or multi-line answer falls back to the raw query; a long
   message causes no rewrite; the gate's skip causes none; a cancelled handle stops before the second call.
8. `make test PRESET=gcc-15-debug` passes.
9. `make local-gate PRESET=clang-22-libcxx-debug` → `GATE PASSED`.
10. One commit: `feat(brain): a short follow-up is rewritten before retrieval`, deleting this task file.

## Files

1. `lib/domains/brain/src/handlers/llm_handler.cpp` — the trigger, the rewrite call and the fallback.
2. `lib/core/include/core/telemetry/itelemetry.hpp`, `lib/infra/telemetry/src/metrics.cpp`.
3. `lib/domains/brain/tests/test_llm.cpp`.
4. `scripts/gen_domain_rules.py`, `docs/DOMAIN_RULES.md`, `docs/MEMORY.md`, `docs/ARCHITECTURE.md`.

## Dependencies

- After 123 (the gate) and after 124 (the expanded search consumes the query).
- The reply client's own bound contract (`GenerateRequest::bound`) exists from the facts task.

## Out of scope

- A second model or a smaller dedicated rewrite model: one bounded call on the reply client is the whole budget.
- A rewrite cache or a per-chat query memory.
- Rewriting the web or tool retrieval query: each owns its own query text.
