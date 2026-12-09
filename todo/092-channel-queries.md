# 092 — core,channel_tg: channel queries are chat-scoped and read-only

**Status: decided, not implemented.**

## Why

A tool that reads history needs a seam that cannot wander. [MVP Tools](mvp_tools.md) § Channel queries puts
`IChannelQueries` in `core` and the implementation in a new `channel_tg/src/queries/` area: `IChannel` stays
lifecycle-only, and every query is chat-scoped by contract, so a query that would cross chats does not exist.

## Acceptance Criteria

1. `lib/core/include/core/channel/queries.hpp` declares `IChannelQueries` with `list_chats`, `history_around`,
   `search_messages` and `search_chats` as coroutine queries returning `std::expected<…, Error>` and bounded DTOs —
   no TDLib type leaves the adapter.
2. `history_around` and `search_messages` take the triggering chat and return only that chat's messages;
   `list_chats` and `search_chats` return titles and metadata and no message text from another chat; every result set
   is bounded in the contract (≤50 messages, ≤50 around, ≤20 chats).
3. The implementation lives in `lib/domains/channel_tg/src/queries/` — a new ladder area inserted before `channel/`
   in `lib/domains/channel_tg/CMakeLists.txt` — and reads through the `ITdClient` seam only; the TDLib function names
   are checked against the installed headers at implementation time.
4. New `RequestKind` entries exist in `lib/domains/channel_tg/src/requests/request_tracker.hpp` for every query, and
   the receive loop dispatches a response by what was asked, never by the result's type.
5. A failing query is an `Error` with a stable code, logged once; it never throws through the receive thread and
   never publishes a chat message.
6. `lib/domains/channel_tg/tests/` pins the chat scope (a request naming another chat returns nothing of it), the
   result bounds and the empty answer; the query cases are tagged `[RULE-ACCESS-09]` — the catalog row flips in task
   093 with the tool path that makes the rule true.
7. `make test PRESET=gcc-15-debug` passes; `make asan && make tsan` passes.
8. `make local-gate PRESET=clang-22-libcxx-debug` → `GATE PASSED`.
9. One commit: `feat(core,channel_tg): channel queries are chat-scoped and read-only`, deleting this task file.

## Files

1. `lib/core/include/core/channel/queries.hpp`.
2. `lib/domains/channel_tg/src/queries/` — the implementation, its `TgChannel` surface and the factory wiring.
3. `lib/domains/channel_tg/src/requests/request_tracker.hpp`, `lib/domains/channel_tg/CMakeLists.txt`.
4. `lib/domains/channel_tg/tests/` (the query tests and the fake `ITdClient` answers).
5. `docs/ARCHITECTURE.md` § Domain Boundaries (the ladder's next area).

## Dependencies

- After 091 (the tool contract that consumes it).

## Out of scope

- The five tools — task 093.
- Membership, moderation and profile operations: they are `IChannelManagement` and arrive with their phases.
