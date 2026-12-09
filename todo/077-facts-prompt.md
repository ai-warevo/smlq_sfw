# 077 — brain: the prompt uses the facts it knows

**Status: decided, not implemented.**

## Why

Stored facts are worth nothing until the reply is built from them. [MVP Facts](mvp_facts.md) § Prompt adds a "what
you know about him" section: at most 20 facts, 600 tokens, only at or above the confidence floor. The budget table in
[MEMORY](../docs/MEMORY.md) already reserves the Facts row at priority 4, so this commit fills it instead of adding a
second budget.

## Acceptance Criteria

1. `PromptBudget` gains its Facts cap (600 tokens) and `PromptRequest`/`BudgetPromptBuilder` gain the facts input;
   the section is emitted as one `system` message after the persona, one `key: value` line per fact, included whole
   or dropped whole in the table's priority order, and the drop is recorded in `PromptRecord`.
2. `LlmHandler` reads at most 20 facts of the chat at `facts.min_confidence` through `IMemoryStore::facts_for` and
   hands them to the builder; a store failure is one `Warn` and a prompt without the section, never a failed reply.
3. `facts.min_confidence` (0.6) is added to the `facts` config section by the documented procedure in
   [CONFIGURATION § Adding a setting](../docs/CONFIGURATION.md), with its example value, doc row and `config_test`
   default.
4. `facts_used_total` is served on `/metrics` and incremented once per fact that reached a prompt; ARCHITECTURE §
   Observability and RUNTIME list it.
5. `lib/domains/brain/tests/test_prompt.cpp` pins the section's cap, its priority, the 20-fact bound, the confidence
   floor, and the whole-or-dropped rule; a fact below the floor is stored but absent from the prompt.
6. `docs/MEMORY.md` § Prompt and § Prompt budget describe the section and flip the Facts row from reserved to used,
   and the page carries the phase's lasting decisions once the plan is removed.
7. `make test PRESET=gcc-15-debug` passes.
8. `make local-gate PRESET=clang-22-libcxx-debug` → `GATE PASSED`.
9. One commit: `feat(brain): the prompt uses the facts it knows`.
10. The same commit closes the phase: delete `todo/mvp_facts.md` and move its row in
    [ROADMAP](../docs/ROADMAP.md) from Planned to Delivered with the one-line summary.

## Files

1. `lib/domains/brain/include/brain/prompt_builder.hpp`, `lib/domains/brain/src/prompt/budget_prompt_builder.cpp`.
2. `lib/domains/brain/src/handlers/llm_handler.{hpp,cpp}`.
3. `lib/core/…/config/facts.hpp`, `lib/core/src/config/facts.cpp`, `config.json.example`,
   `lib/core/tests/config_test.cpp`.
4. `lib/core/include/core/telemetry/itelemetry.hpp`, `lib/infra/telemetry/src/metrics.cpp`.
5. `lib/domains/brain/tests/test_prompt.cpp`, `lib/domains/brain/tests/test_llm.cpp`.
6. `docs/MEMORY.md`, `docs/ARCHITECTURE.md`, `docs/RUNTIME.md`, `docs/ROADMAP.md`, `todo/mvp_facts.md` (deleted).

## Dependencies

- After 076.

## Out of scope

- Fact retention or expiry beyond the upsert that can overwrite a value.
- Any new prompt section: mood, personality and the rest arrive with their own phases.
