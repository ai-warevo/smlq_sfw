# 071 — Decide inbound acceptance in an InboundPolicy

## Context

`TgChannel::accept_message()` is the inbound decision: thirteen checks in a fixed order — outgoing, self-sent, chat kind known, private chat, user sender, sender kind known, regular sender, admitted, text content, backlog boundary set, backlog date, duplicate — each with its own `Trace`/`Debug` line that the tests assert on (`not a private chat chat=… chat_type=…`, `sender type not known yet … sender=…`). It reads the roster and the dedup cache and takes the message's date and the backlog boundary; nothing else.

Once the roster and the cache are units (070), the decision itself can be a pure function over values: the channel gathers the facts, the policy returns the first drop and its reason, the channel logs the reason's line and counts `filtered`. The order of the checks and the strict `<` of the backlog comparison are the contract; the policy must not change either.

## Scope

Extract to `lib/domains/channel_tg/src/`:
- `inbound_policy.{hpp,cpp}` — `struct InboundFacts { bool is_outgoing; bool is_self; std::optional<ChatKind> chat_kind; std::optional<SenderKind> sender_kind; bool admitted; bool has_text; std::optional<std::int64_t> backlog_boundary; std::int64_t date; bool duplicate; }` and `enum class DropReason { outgoing, self_sent, chat_unknown, not_private, non_user_sender, sender_unknown, not_regular, not_admitted, non_text, before_ready, backlog, duplicate }` with `decide(const InboundFacts&) -> std::optional<DropReason>`, evaluating the reasons in the order `accept_message` does today.

The channel builds `InboundFacts` from the `td_api::message`, the roster, the cache and the boundary, and reproduces each log line from the `DropReason` with the same wording and the same fields (`chat_type_name`, `user_type_name` move to the policy header as `kind_name` overloads, or stay in the channel — whichever keeps the lines byte-identical). `handle_new_message` keeps the empty-text `Warn` and the rate limit, which come after the filter.

## Acceptance Criteria

- [ ] The pair exists under `src/`, with a hand-written include guard and a one-line responsibility comment.
- [ ] `tg_channel.cpp` no longer has `accept_message` as a chain of `if`s; the log lines of the filter are byte-identical to before the change and the `filtered` metric is still counted for every drop.
- [ ] A new `tests/test_inbound_policy.cpp` pins the order of the twelve drop reasons — each case builds facts that satisfy every earlier check and fails exactly one — and the strict `<` of the backlog comparison (a message dated at the boundary passes, one dated a second before is backlog, no boundary means `before_ready`); cases are tagged with RULE-CHAT-01…09.
- [ ] The policy has no TDLib, bus, telemetry, logger, clock, filesystem, network or global state; `now` is a value.
- [ ] The 79 integration cases are unchanged and pass, including the log-line assertions of the filter cases.
- [ ] `lib/domains/channel_tg/CMakeLists.txt` lists the new sources with the dependency boundaries intact.
- [ ] `make quick DOMAIN=channel_tg PRESET=clang-22-libcxx-debug` passes.
- [ ] `make gate PRESET=clang-22-libcxx-debug` passes.
- [ ] CMake and `.cpp` changed: `make test PRESET=gcc-15-debug` passes.

## Dependencies

- After 070.

## Deliverable

`InboundPolicy` as a pure unit with its order pinned by unit tests, and the channel reduced to gathering facts and logging reasons.
