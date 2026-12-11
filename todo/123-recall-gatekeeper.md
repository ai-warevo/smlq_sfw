# 123 — brain: a low-information turn skips recall

**Status: decided, not implemented.**

## Why

Every burst embeds the last three turns and searches the chat's embeddings, even when the message carries nothing to
search for: `ok`, `lol`, an emoji. The embedding is one extra round trip on the reply path, and the excerpt section
it fills is where loosely related past turns crowd the prompt — the local model then reads noise as context.
[MEMORY § Recall](../docs/MEMORY.md#recall) states today's rule; this task adds the gate that skips both calls for a
turn that does not warrant historical context.

## Acceptance Criteria

1. `TurnPipeline::run` decides once, before the recall block, on the burst's **last** message (the one being
   answered): after trimming, it must hold at least `kMinInformationalLetters = 4` letters or digits. A message that
   is empty, punctuation-only, emoji-only or shorter (`ok`, `lol`, `brb`, `ага`, `+`) skips recall. The predicate is
   a pure function in `turn_pipeline.cpp`'s anonymous namespace and the number is a constant pinned by the test.
2. When the gate skips: no `ILLMClient::embed`, no `IMemoryStore::similar_messages`, and no excerpt section in the
   prompt. The window, the facts, the approved profile, the presence pause and the generation are untouched, and the
   reply still goes out. One `Debug` line names the trace and the skip reason, never the text.
3. Observability: `recall_gate_total{status="searched|skipped"}` counts the decision, and `memory_search_top_score`
   observes the best hit's cosine on a searched turn — a histogram, so the score floor the idea also asks for can be
   calibrated from data instead of guessed. Both are served on `/metrics` through `ITelemetry`; no text or id becomes
   a label.
4. `RULE-MEMORY-05` in `scripts/gen_domain_rules.py` gains the skip (a turn without informational content does not
   embed or search), its existing pinned cases stay green, and one new case is tagged `[RULE-MEMORY-05]`;
   `docs/DOMAIN_RULES.md` is regenerated.
5. `docs/MEMORY.md` § Recall and [Event flow](../docs/EVENT_FLOW.md) describe the gate;
   the metrics are listed in [Runtime § Health endpoint](../docs/RUNTIME.md#health-endpoint).
6. `lib/domains/brain/tests/test_llm.cpp` pins: an ack, an emoji and a short burst cause no embed and no search; an
   informative message still searches; the skipped turn's prompt still carries the window and the facts; the gate
   counts one decision per burst and the top score is observed on a searched one.
7. `make test PRESET=gcc-15-debug` passes.
8. `make local-gate PRESET=clang-22-libcxx-debug` → `GATE PASSED`.
9. One commit: `feat(brain): a low-information turn skips recall`, deleting this task file.

## Files

1. `lib/domains/brain/src/turn/turn_pipeline.cpp` — the predicate, the skip and the one decision.
2. `lib/core/include/core/telemetry/itelemetry.hpp`, `lib/infra/telemetry/src/metrics.cpp` — the counter and the
   histogram.
3. `lib/domains/brain/tests/test_llm.cpp`.
4. `scripts/gen_domain_rules.py`, `docs/DOMAIN_RULES.md`.
5. `docs/MEMORY.md`, `docs/EVENT_FLOW.md`.

## Dependencies

- None: Recall is delivered. Runs before 125, which reuses the gate.

## Out of scope

- A phatic phrase list ("good night", "как дела"): "short and content-free" is the measurable test, and a phrase list
  is a locale-bound maintenance cost.
- The similarity floor itself: the top-score histogram ships here; the floor lands only when the distribution is
  observed.
- Skipping the recent-window read or the facts read: the gate is about the embedding and the excerpts only.
