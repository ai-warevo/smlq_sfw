# 129 — domains/tools: remember_note and search_notes

**Status: decided, not implemented.**

## Why

The note store of task 128 exists but nothing writes or reads it. [MVP Tools](mvp_tools.md) § Notes gives the model
two actions: keep a reference snippet the user asked it to keep, and find one later. The tools are the explicit entry
point — no automatic extraction of every number in a chat — so the store holds what the user meant to keep.

## Acceptance Criteria

1. `remember_note{text}` (string 1–2,000, required) and `search_notes{query}` (string 1–200, required) are tools in
   the registry of task 093 (the tools domain), with `additionalProperties: false`; the executor's argument
   validation rejects any other shape with `TOOL_ARGUMENTS_INVALID`.
2. `remember_note` stores through `IMemoryStore::save_note`, then embeds the text through `ILLMClient::embed` (one
   attempt, the existing 2 s connect and 10 s total pins) and calls `save_note_embedding`; a failed embed is one
   `Warn` and the note stays keyword-searchable; a full store is a `NOTE_LIMIT` error result; a success is
   `{"stored":true}`.
3. `search_notes` embeds the query (a failed embed is one `Warn` and keyword-only), calls
   `notes_matching` first and `similar_notes` for the rest, deduplicates by note id, returns at most five notes, and
   cuts each text at 400 code points with an ellipsis; the result is `{"notes":[{text}]}` inside the runner's tool
   result budget.
4. Both tools are chat-scoped to the triggering chat; note text never reaches a log or a metric label; one `Debug`
   line names the tool, the count and the `trace_id`.
5. `lib/domains/tools/tests/` pins: the argument validation; the store-then-embed order; an embed failure that keeps
   the note; the keyword-first merge, dedupe, five-note cap and truncation; chat scope; the `NOTE_LIMIT` error result.
6. `todo/mvp_tools.md` § Modules gains the notes tools; the catalog is seven tools, so task 122's static/retrieval
   switch computes with them, and 122 still closes the phase.
7. `make test PRESET=gcc-15-debug` passes; `make asan && make tsan` passes.
8. `make local-gate PRESET=clang-22-libcxx-debug` → `GATE PASSED`.
9. One commit: `feat(tools): remember_note and search_notes`, deleting this task file.

## Files

1. `lib/domains/tools/src/providers/` — one file per tool; `lib/domains/tools/src/registry/` — the catalog construction.
2. `app/src/wiring/graph.{hpp,cpp}` (the store and client injection).
3. `lib/domains/tools/tests/`.
4. `lib/core/include/core/telemetry/itelemetry.hpp`, `lib/infra/telemetry/src/metrics.cpp` only if the existing
   `tool_calls_total{tool,status}` needs no new label value — the tool name is a registry enum.
5. `todo/mvp_tools.md`.

## Dependencies

- After 128 (the store) and 093 (the registry and the five v1 tools); before 122, which closes the phase.

## Out of scope

- Extracting notes from chat without a call: an automatic sweep stores noise and makes the user's silence ambiguous.
- `forget_note`, editing a note, or a note browser.
- Cross-chat search: a note is the chat's, like a message.
