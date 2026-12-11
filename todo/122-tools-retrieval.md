# 122 — brain: a large tool catalog is retrieved by intent

**Status: decided, not implemented.**

## Why

The Tools phase caps the exposed catalog at 8 tools and 1,200 characters — the 700-token Task-instructions reserve of
the prompt budget. Later phases push the registry past it (Photos, Voice, Web, Contacts, Messages, Groups), and
truncating or silently dropping tools is not an answer. [MVP Tools](mvp_tools.md) § Tool retrieval adds the reference's
metatool: the model states what it wants to do, the catalog is searched by meaning, and only the best matches are
injected into the next round's `tools`. The working prototype is `../batrak/src/app/005-embeddings-metatool/`; its own
takeaways (duplicate lookups, mood-tag contrast, out-of-range arguments) are pinned here.

This task runs after 093 and after the notes tools of 128/129 even though it carries the next free backlog number; it
is the Tools phase's last task and closes the phase.

## Acceptance Criteria

1. The tool contract of task 137 gains `ToolSpec.search_text` — the catalog's Russian context tags, which the LLM
   adapter ignores so they never reach the model; Brain's loop gains
   `ToolOutcome{core::llm::ToolResult result, std::vector<std::string> expose}` and the `find_tools` metatool, which
   Brain intercepts before it calls `core::IToolExecutor`. The five v1 tools declare three to four tags in their
   `ToolSpec`.
2. Brain computes the mode once from `core::IToolExecutor::list_tools()`: **static** when the real catalog is at most
   8 tools and its serialized `tools` payload at most 1,200 characters (unchanged v1 behaviour, the metatool never
   exposed), **retrieval** above that. At most 32 built-in tools may be registered; [MVP MCP](mvp_mcp.md) raises the
   merged catalog to 64, and the **exposed** payload stays within the same 8-tool/1,200-character bound. Brain holds
   no registry.
3. `brain/src/tools/tool_index.{hpp,cpp}` indexes every real catalog tool's `ToolSpec.search_text` through the injected
   `ILLMClient::embed` — lazily on the first lookup, all or nothing: any embed failure aborts the build, returns the
   error and retries on the next lookup; no partial index hides a tool. `find(query, top_k=3)` embeds the query once,
   ranks by cosine similarity (a local helper that skips zero-norm and non-finite vectors, as the store does) with a
   stable tie-break on catalog order.
4. `find_tools` is exposed in retrieval mode only and is Brain's own metatool — it is never routed to
   `IToolExecutor`: parameters `intent` (string 1–200, required) and `mood` (string ≤120, optional),
   `additionalProperties` false; any other key, a missing or empty intent or a wrong type is a
   `TOOL_ARGUMENTS_INVALID` error result and no lookup. The query text is `"Действие: {intent}."` plus
   `" Настроение: {mood}."` when the mood is given; a successful lookup returns `{"found_tools":[…names…]}` and sets
   `expose` to the three names.
5. Retrieval mode exposes `find_tools` alone in round 1; a lookup replaces the exposure with the metatool plus the
   found tools, and the exposed payload drops the lowest-scored entries until it fits 1,200 characters. At most two
   lookups per message and at most one per round: a duplicate or a third lookup is an error result, never executed —
   the reference's duplicate-call lesson.
6. The runner executes only tools in the current exposure through `core::IToolExecutor`; a catalog name outside it is
   a `TOOL_UNKNOWN` result. An exposure-bearing outcome is applied after the round's calls and takes effect in the
   next request, never mid-round.
7. A failed index build or an empty lookup exposes every real tool and returns
   `{"found_tools":[],"fallback":true}`: the model always has somewhere to go, the reply proceeds, and one `Warn` and
   `tool_lookup_total{status="fallback"|"empty"}` record it. `tool_lookup_total{status="ok"|"empty"|"fallback"}` is
   served on `/metrics`; the call itself is already `tool_calls_total{tool="find_tools"}` and `tool_latency_seconds`.
8. The intent, the mood, the query text and the found tools' content never reach a log or a label; one Debug line
   names the trace id, the found tool names, the count and the status. No new error code and no new setting.
9. `lib/domains/brain/tests/test_tool_index.cpp` pins the lazy build (one embed per entry, none on the second find),
   the ranking and the stable tie, a zero-vector skip, and a failed build retrying on the next call;
   `lib/domains/brain/tests/test_tools.cpp` pins the static/retrieval switch, the round-1 payload, the exposure swap,
   the per-round and per-message lookup caps, an unexposed call, both fallbacks, the argument rejection and the
   exposed-payload cap.
10. `docs/EVENT_FLOW.md` and `docs/RUNTIME.md` § Health endpoint describe retrieval mode; `docs/ROADMAP.md`'s Tools row
    moves from Planned to Delivered with the one-line summary.
11. `make test PRESET=gcc-15-debug` passes; `make asan && make tsan` passes.
12. `make local-gate PRESET=clang-22-libcxx-debug` → `GATE PASSED`.
13. One commit: `feat(brain): a large tool catalog is retrieved by intent`, deleting this task file.
14. The same commit closes the phase: delete `todo/mvp_tools.md` and move its row in [ROADMAP](../docs/ROADMAP.md)
    from Planned to Delivered.

## Files

1. `lib/domains/brain/src/tools/` — `tool_index.{hpp,cpp}` and `find_tools.cpp` (the mode, the exposure bounds and the
   metatool); `lib/domains/tools/src/registry/` — the five specs' `search_text`; `lib/domains/brain/CMakeLists.txt`.
2. `lib/domains/brain/include/brain/turn_pipeline.hpp`, `lib/domains/brain/src/turn/turn_pipeline.cpp` and the
   tool runner — the per-round exposure, the
   exposed-only execution and the outcome hand-off.
3. `lib/domains/brain/src/orchestrator/orchestrator.cpp` — the executor and the index wired with the injected
   `ILLMClient` and `ITelemetry`.
4. `lib/core/include/core/telemetry/itelemetry.hpp`, `lib/infra/telemetry/src/metrics.cpp`.
5. `lib/domains/brain/tests/test_tool_index.cpp`, `lib/domains/brain/tests/test_tools.cpp`,
   `lib/domains/tools/tests/` (the tags).
6. `docs/EVENT_FLOW.md`, `docs/ROADMAP.md`, `todo/mvp_tools.md` (deleted).

## Dependencies

- After 093 and 128/129 (the notes tools run after 093 and before this task); the Mood and Facts phases need no seam
  here.

## Out of scope

- A second metatool (argument help, tool chaining).
- Persisting the tool embeddings: the index is in process and rebuilt on restart.
- Making the bot's mood a server-side query term rather than the model's optional hint.
- Any change to `core`, the reply contract, config, storage or the channel.
- MCP tools and the larger merged catalog — [MVP MCP](mvp_mcp.md).
