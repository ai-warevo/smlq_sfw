# MVP Tools

## Goal

The bot can act instead of only answering: the model asks for a typed tool, Brain decides it and owns the loop, and a
sibling `domains/tools` domain executes it on the triggering chat with that sender's authority — the result returns to
the model inside one bounded loop.

## Scope

- One tool contract (native OpenAI function calling) and one bounded loop per message.
- Tool execution as a sibling domain, so Brain never links an executor or a provider.
- Read-only Telegram tools and one expressive action.
- A channel query seam, separate from the lifecycle-only `IChannel`.
- Structured output for a generation that is not a reply stays its own request.
- An intent-retrieval metatool once the catalog outgrows the prompt.
- A note store the model writes and searches through two tools (tasks 128 and 129), so a code, a flag or a link the
  user asked it to keep survives the conversation that buried it.

The phase's tasks are 137 (the domain and its executor), 091 (the native protocol and the loop), 092/093 (the channel
queries and the first five tools), 128/129 (the notes store and its tools) and 122 (the retrieval, which closes the
phase). Task 141 follows the phase: it switches the model-level eval suite to the real turn pipeline so
`expected_tools` and `expected_state` are asserted from what the bot actually did.

## Modules

### Tool contract

- `core/tools/tool.hpp`: `ToolSpec{name, description, parameters_json}`, `ToolCall{id, name, arguments_json}`,
  `ToolResult{call_id, content, is_error}`, `ToolCatalog{version, specs}` and
  `ToolInvocation{trace_id, chat_id, sender_user_id, call, timeout}`; `core/tools/executor.hpp` declares
  `core::IToolExecutor` (`list_tools`, `execute`). `GenerateRequest.tools` and `GenerateResponse.tool_calls` carry
  the same values, so the model's wire contract and the in-process contract are one set of types. `ChatMessage` gains
  `tool_calls` and `tool_call_id`, so the loop can replay an assistant call turn and the results after it.
- Native, not encoded in the reply: the request carries the OpenAI `tools` array, `tool_choice: "auto"` and `parallel_tool_calls: true`, and the deployed `docker/gemma-chat-template.jinja` already renders that protocol — the `<tools>` preamble, an assistant turn's `<tool_call>` blocks and each `role: "tool"` result as `<tool_response>`, merging the adjacent user turn — because `docker/compose.yml` already runs `--jinja` with it ([DOCKER § Profiles](../docs/DOCKER.md#profiles)). A working prototype against the same server is `../batrak/src/app/004-tool-call/`.
- A reply turn is plain assistant `content`, validated as non-empty and at most 4,096 code points; `finish_reason: "length"` is a cut reply, `"tool_calls"` is a complete turn that asks for work. `response_format` is not sent when `tools` is — llama.cpp applies one grammar per request and `tools` with a `json_schema` is the pair that fails; the reply object `{reply, actions}` retires with it.
- `actions` retires too: a photo or a voice note is a tool (`take_photo`, `record_audio`), so no later phase adds a second action mechanism beside the loop.
- A structured generation that is not a reply uses the same client with an optional `GenerateRequest.response_schema`: the adapter sends `response_format` only then, checks that the content is a JSON object and hands the text to the caller, which parses and range-checks its own fields. Facts and Mood use that vehicle, never the reply.
- Parallel calls are executed, not ignored: one `role: "tool"` message per `tool_call_id`, appended before the next request; an id the server omits is synthesized (`call_<round>_<index>`) so the replay correlates by construction.

### Loop

- `brain::ToolRunner` inside the turn pipeline (`TurnPipeline`, which the turn handler calls): generate → execute every
  call of the turn through `core::IToolExecutor::execute` → append the results → generate again.
- Bounds: at most 4 rounds, 4 executed calls per round, 1,000 tokens of tool results (≈3,000 characters, the Tool
  results row of [MEMORY § Prompt budget](../docs/MEMORY.md#prompt-budget)) in total, 10 s per tool and 90 s per
  message; cancellation is checked between rounds and between executions. The executor enforces the per-call deadline
  and the 8 KiB result cap too, so a hung provider cannot hold the lane even if the loop's own timer is late.
- Every call is validated before it runs: an unknown name is `TOOL_UNKNOWN`; arguments that are not a JSON object,
  carry an unknown key, a wrong type or an out-of-range value are `TOOL_ARGUMENTS_INVALID`; calls past the per-round
  limit are `TOOL_CALLS_EXCEEDED`. Each becomes an error result the model can self-correct from, never a chat message.
- A result that would exceed the remaining result budget is cut at a character boundary (or answered with an explicit
  budget-exhausted error result), so every `tool_call_id` always gets one answer; exhausting the bounds publishes the
  last text reply, or the fixed fallback when there is none.
- Tool parameter schemas carry descriptions and small enums only: no large `maxLength`/`minLength`, because the
  schema-to-grammar conversion can reject the whole request; the range is enforced in C++ and stated in the description.

### Channel queries

- `core/channel/queries.hpp`: `IChannelQueries` — `list_chats`, `history_around`, `search_messages`, `search_chats`. `IChannel` stays lifecycle-only, so the composition root still holds no channel it could drive around the bus.
- Implemented in `channel_tg` as a new `src/queries/` area inserted before `channel/`; the ladder check enforces the order.
- Every query is chat-scoped: `history_around` and `search_messages` read only the triggering chat; `list_chats` and `search_chats` return titles and metadata, never message text from another chat.

### Tools v1

- `list_chats` (≤50), `view_messages_around` (≤50 before and after), `search_messages` (chat-scoped, ≤50), `search_chats` (titles, ≤20), `react_with_emoji` (fixed allowlist, U+FE0F stripped, `chatAvailableReactions` checked, a refused reaction is result text).
- Every tool owns its argument validation and returns a compact JSON result. The registry lives in
  `lib/domains/tools/` and is built by the domain's `create_tool_executor`; it is bounded at 32 built-in tools, and
  [MVP MCP](mvp_mcp.md) raises the merged catalog bound to 64. Which tools the model sees depends on its size (see
  below).
- State-changing tools beyond a reaction arrive with the phases that own their commands (photos, voice, contacts, messages, groups).

### Tool retrieval

- Task 122 adds the metatool and the retrieval mode once the five v1 tools land.
- The exposed catalog is the prompt's budget, not the registry's: at most 8 tools and 1,200 characters are sent per
  request, paid from the 700-token Task-instructions reserve. A catalog that fits is exposed whole — the metatool is
  never exposed and v1 behaves exactly as above.
- Above that bound the registry switches to retrieval mode: round 1 exposes a single metatool, `find_tools`
  (`intent` required, `mood` optional), and the model states what it wants to do; `brain::ToolIndex` reads the catalog
  through `core::IToolExecutor::list_tools()`, embeds each tool's search text (name, description, a few Russian
  context tags) through the same `ILLMClient::embed` recall already uses, ranks by cosine similarity and exposes the
  top three in the following rounds.
- The index is built lazily on the first lookup, all or nothing, and never persisted; a failed build retries on the
  next lookup. Lookups are bounded to two per message and one per round — the reference's duplicate-call lesson —
  and the exposed payload never exceeds 1,200 characters, so a low-scoring tool is dropped rather than overrunning
  the budget.
- A failed index build or an empty lookup exposes every tool instead: retrieval is enrichment, so the model is never
  left without an action, and the reply is never blocked by a slow or unreachable embedder.
- A tool executes only when it is in the round's exposure; the registry above the bound is never a list the model
  can address whole.

### Notes

- Task 128 adds the chat-scoped `notes` and `note_embeddings` tables behind `IMemoryStore`; task 129 adds the two
  tools as `domains/tools` provider files, taking the catalog to seven.
- `remember_note` (text 1–2,000) keeps a reference snippet the user asked to keep: the store's row first, then the
  embedding, so a failed embed keeps the keyword search and never the text. `search_notes` (query 1–200) finds one by
  exact keyword (the codes and flags embeddings are worst at) or by meaning, keyword hits first, at most five notes cut
  to 400 code points each.
- A note is the user's own reference data: never logged, never extracted automatically, and never deleted by message
  retention. Message retention and a note's own lifetime are separate decisions.

## Observability

- The tools domain reports `tool_calls_total{tool,status}` and `tool_latency_seconds{tool}` (the tool label is a
  bounded enum from its registry); Brain reports `llm_tool_rounds` (the loop) and
  `tool_lookup_total{status="ok|empty|fallback"}` (the retrieval).
- Add `TOOL_UNKNOWN`, `TOOL_ARGUMENTS_INVALID`, `TOOL_TIMEOUT`, `TOOL_UNAVAILABLE`, `TOOL_ROUNDS_EXCEEDED` and `TOOL_CALLS_EXCEEDED`.
- Never log tool arguments, results, a retrieval intent or the query text it produced.

## Technical Decisions

1. One path for "the model asked for something" — native tool calling — so no later phase adds a second action mechanism beside it, and a reply carries text only.
2. A tool is a `core` spec plus an executor in a sibling domain: `brain` holds only the loop and the exposure, and
   `domains/tools` holds the registry, the validation, the routing and the providers. The app injects the executor as
   `core::IToolExecutor`, so a networked executor replaces the implementation, not the caller.
3. The loop is bounded in every dimension; a model that keeps asking for tools is stopped by the round cap, not by hope.
4. Chat scope is a property of the contract, not of each tool's discipline: a query that would cross chats does not exist.
5. Structured output for a generation that is not a reply is a separate schema-constrained call, not a field bolted onto the reply: a tool turn and a JSON object cannot share one request.
6. A catalog that outgrows the prompt is retrieved, never truncated: the model asks for an intent, the catalog is searched by meaning, and only the best matches are exposed — with the whole registry as the fallback when retrieval is unavailable.

## Target Modules & Interfaces

- **Core**: `ToolSpec`, `ToolCall`, `ToolResult`, `ToolCatalog`, `ToolInvocation`, `IToolExecutor`, `IChannelQueries`,
  `GenerateRequest.response_schema`.
- **Tools**: the registry and catalog, the argument validators, the providers (channel, notes, media, MCP), the
  executor with its timeout/result bound, and `create_tool_executor`.
- **Channel**: `channel_tg/src/queries/`, `RequestKind` entries for the new queries.
- **Brain**: `ToolRunner`, `ToolIndex`, `find_tools`; it includes no tool implementation and no MCP type.
- **Storage**: `notes` and `note_embeddings` behind `IMemoryStore` (task 128).
- **Config**: `llm.tools.max_rounds` (4); no setting for retrieval — the threshold reuses the exposure budget.
- **Metrics/tests**: the request carries the native tools, the validator's text/call/both/cut cases, parallel calls,
  round and call caps, result budget, argument rejection as a result, chat scope, reaction allowlist, cancellation
  between rounds; retrieval mode's switch, ranking, exposure swap, lookup caps and both fallbacks.

## Success Criteria

- [ ] A question about earlier history is answered by a tool call, not by an empty reply.
- [ ] A reference snippet the user asked to keep is stored and found later by keyword or meaning.
- [ ] No tool reads another chat's messages.
- [ ] The round, call, result and time bounds hold; a broken tool still yields a reply.
- [ ] Every call is one log line and one counter, with no content in either.
- [ ] The reply turn is plain text; no request sends `response_format` and `tools` together.
- [ ] A catalog above the exposure bound is answered through a retrieved tool, not a truncated one.
- [ ] The embedder being down leaves every tool available and the reply unaffected.
- [ ] Brain holds no tool implementation and no MCP type; the executor is a `core` query injected by the app.
