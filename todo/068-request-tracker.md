# 068 — Move request bookkeeping into a RequestTracker

## Context

Every request to TDLib goes through `send_tracked_request`: it takes the next query id, registers the request under its kind, trace and chat in a table bounded to 1,024 entries (the oldest is forgotten, with a `Warn`), and only then sends it, so the receive thread never sees a response to a request it cannot look up yet. The answer is applied by what was asked, never by the type of what came back.

That bookkeeping is one cohesive unit with its own mutex (`requests_mutex_`: the receive thread, the prompt thread and the bus pool all send), and `RequestKind` with its `name`, `is_login`, `credential` and `error_code` tables is pure. Together with the `inflight_sends_` list that correlates a provisional `sendMessage` answer with its outcome update, this is the part of `TgChannel` that has no business rule in it — only correct bookkeeping.

## Scope

Extract to `lib/domains/channel_tg/src/`:
- `request_tracker.{hpp,cpp}` — `enum class RequestKind` (the 14 kinds) with its four tables, `PendingRequest`, and a `RequestTracker` owning the bounded table and its mutex: `register_request(kind, trace_id, chat_id) -> (id, forgotten_id)` and `take(req_id) -> std::optional<PendingRequest>`. A forgotten entry is reported to the caller, which logs the existing `Warn`.
- `inflight_sends.hpp` — `InflightSends`: `remember(chat_id, provisional_id, trace_id)` bounded to 256, `take_trace(chat_id, provisional_id)`.

`TgChannel` keeps `client_` and `send_tracked_request`'s order: register first, then `client_->send`. The tables stay exactly as they are; this is a move, not a redesign.

## Acceptance Criteria

- [ ] The two units exist under `src/`, each with a hand-written include guard and a one-line responsibility comment.
- [ ] `tg_channel.cpp` no longer defines `RequestKind`, `PendingRequest`, `requests_`, `next_query_id_` or `inflight_sends_`; `send_tracked_request` still registers before it sends and the receive thread still takes the entry before applying the answer.
- [ ] A new `tests/test_request_tracker.cpp` pins the bookkeeping: the bound (1,024) with the oldest forgotten and reported, `take` on an unknown id, take-once behaviour, the `name`/`error_code` mapping of every kind, `is_login`/`credential` for the five login kinds, and the trace correlation through `InflightSends`; cases are tagged with the rule ID they pin (the stable-code half of RULE-CONTENT-06).
- [ ] The existing integration cases for query responses, send outcomes and the shutdown bookkeeping are unchanged and pass.
- [ ] `lib/domains/channel_tg/CMakeLists.txt` lists the new sources with the dependency boundaries intact.
- [ ] `make quick DOMAIN=channel_tg PRESET=clang-22-libcxx-debug` passes.
- [ ] `make gate PRESET=clang-22-libcxx-debug` passes.
- [ ] A mutex is moved: `make asan PRESET=gcc-15-asan` and `make tsan PRESET=gcc-15-tsan` are run and their results recorded; a host-caused failure (the container refusing ASLR) is reported, not treated as a pass.
- [ ] CMake and `.cpp` changed: `make test PRESET=gcc-15-debug` passes.

## Dependencies

- After 067.

## Deliverable

`RequestTracker` and `InflightSends` as private units, their unit tests, and `TgChannel` using them.
