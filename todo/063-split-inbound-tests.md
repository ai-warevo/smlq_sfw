# 063 — Split the inbound filter and publish tests, tag them by rule

## Context

The 79 cases of `test_tg_channel.cpp` mix every behaviour of the channel. After 062 the support code is shared; this task and 064–066 move the cases into one file per cohesive group so a failure names its area and the rule tags of a group are visible together.

Inbound is the natural first group: it is the largest (about 370 lines for the filter, 160 for publication) and it pins the rules an implementer of the inbound policy (071) will work against.

## Scope

Create `tests/test_inbound_filter.cpp` (accept filter with its backlog, duplicate and bound cases; husband id 0; chat and sender types come from TDLib; the allowlist follows `updateUser`; contact changes are logged at debug; a failed `getContacts` is retried on the injected clock) and `tests/test_inbound_publish.cpp` (factory builds a channel; `updateNewMessage` publishes; rejected/empty are not published; null payloads; unrelated updates; inbound counted accepted or filtered; the trace id from the injected source; `viewMessages`). Each moved case keeps its name and gains one `[RULE-…]` tag per rule it pins, taken from `docs/DOMAIN_RULES.md`. Cases that pin several rules carry several tags.

## Acceptance Criteria

- [ ] The two new files exist and `test_tg_channel.cpp` no longer contains those cases; every other case of the monolith is untouched.
- [ ] Each moved case carries at least one `[RULE-ACCESS-*]`, `[RULE-CHAT-*]` or `[RULE-RATE-*]` tag that matches a `RULE-*` ID of the catalog, written in uppercase with hyphens (Catch2 compares tags case-insensitively).
- [ ] The "pinned by" column of `docs/DOMAIN_RULES.md` already names these cases (061 wrote it against the current case names); a mismatch found here is fixed in the catalog, never by renaming a case.
- [ ] The ctest list (`-N`) is identical to the pre-split list captured by 062.
- [ ] `make quick DOMAIN=channel_tg PRESET=clang-22-libcxx-debug` passes.
- [ ] `make gate PRESET=clang-22-libcxx-debug` passes.

## Dependencies

- After 062.

## Deliverable

Two focused inbound test files whose cases carry rule tags; the test list unchanged.
