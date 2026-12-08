# MVP Tools

## Goal

The bot can act instead of only answering: the model asks for a typed tool, Brain executes it on the triggering chat with that sender's authority, and the result returns to the model inside one bounded loop.

## Scope

- One tool contract and one bounded loop per message.
- Read-only Telegram tools and one expressive action.
- A channel query seam, separate from the lifecycle-only `IChannel`.

## Modules

### Tool contract

- `core/llm/tool.hpp`: `ToolSpec{name, description, json_schema}`, `ToolCall{id, name, arguments_json}`, `ToolResult{call_id, content, is_error}`; `GenerateRequest.tools` and `GenerateResponse.tool_calls`.
- The reply schema is extended rather than replaced: a turn is either a non-empty `reply` as today, or a `tool_calls` array. The validator accepts exactly one of the two, and the final turn of a conversation must carry the reply.
- Native tool tokens are not assumed: the catalog is injected into the system prompt as a bounded block (at most 8 tools, 1,200 characters), and the model answers through the same strict `response_format`. Tool results return as an assistant turn carrying the call and a user turn carrying the result JSON; the deployed chat template already merges adjacent same-role messages ([DOCKER § Profiles](../docs/DOCKER.md#profiles)).
- Native OpenAI `tools` replaces this encoding when the deployed model and template support it — one adapter change, not a contract change.

### Loop

- `brain::ToolRunner` inside `LlmHandler::handle`: generate → execute the calls → append the results → generate again.
- Bounds: at most 4 rounds, 4 calls per round, 4,000 characters of tool results total, 10 s per tool and 90 s per message; cancellation is checked between rounds.
- A failing tool becomes an error result for the model, never a chat message; exhausting the bounds publishes the last reply, or the fixed fallback when there is none.

### Channel queries

- `core/channel/queries.hpp`: `IChannelQueries` — `list_chats`, `history_around`, `search_messages`, `search_chats`. `IChannel` stays lifecycle-only, so the composition root still holds no channel it could drive around the bus.
- Implemented in `channel_tg` as a new `src/queries/` area inserted before `channel/`; the ladder check enforces the order.
- Every query is chat-scoped: `history_around` and `search_messages` read only the triggering chat; `list_chats` and `search_chats` return titles and metadata, never message text from another chat.

### Tools v1

- `list_chats` (≤50), `view_messages_around` (≤50 before and after), `search_messages` (chat-scoped, ≤50), `search_chats` (titles, ≤20), `react_with_emoji` (fixed allowlist, U+FE0F stripped, `chatAvailableReactions` checked, a refused reaction is result text).
- State-changing tools beyond a reaction arrive with the phases that own their commands (photos, voice, contacts, messages, groups).

## Observability

- Add `tool_calls_total{tool,status}`, `tool_latency_seconds{tool}` and `llm_tool_rounds`.
- Add `TOOL_UNKNOWN`, `TOOL_ARGUMENTS_INVALID`, `TOOL_TIMEOUT`, `TOOL_UNAVAILABLE` and `TOOL_ROUNDS_EXCEEDED`.
- Never log tool arguments or results.

## Technical Decisions

1. One path for "the model asked for something", so no later phase adds a second action mechanism beside it.
2. A tool is a `core` spec plus a Brain-side executor; implementations live in `brain/src/tools/` — the ladder directory inserted before `handlers/` in `lib/domains/brain/CMakeLists.txt` — and the registry is built by `create_orchestrator` from the injected query and telemetry seams.
3. The loop is bounded in every dimension; a model that keeps asking for tools is stopped by the round cap, not by hope.
4. Chat scope is a property of the contract, not of each tool's discipline: a query that would cross chats does not exist.

## Target Modules & Interfaces

- **Core**: `ToolSpec`, `ToolCall`, `ToolResult`, `IChannelQueries`.
- **Channel**: `channel_tg/src/queries/`, `RequestKind` entries for the new queries.
- **Brain**: `ToolRunner`, `ToolRegistry`, one file per tool.
- **Config**: `llm.tools.max_rounds` (4).
- **Metrics/tests**: validator either/or, round and call caps, result budget, chat scope, reaction allowlist, cancellation between rounds.

## Success Criteria

- [ ] A question about earlier history is answered by a tool call, not by an empty reply.
- [ ] No tool reads another chat's messages.
- [ ] The round, call, result and time bounds hold; a broken tool still yields a reply.
- [ ] Every call is one log line and one counter, with no content in either.
