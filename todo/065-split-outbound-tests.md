# 065 — Split the outbound and rate-limit tests, tag them by rule

## Context

Fifth step of the test split: everything the channel sends. The outbound cases (how a `sendMessage` is built, what is rejected before TDLib, the 4096 split, typing, the outcome correlation) and the limiter cases (per-sender tiers, per-chat and global buckets, the 429 cooldown) are two cohesive groups and the second pins the rules the limiter extraction (069) works against.

## Scope

Create `tests/test_outbound.cpp` (send builds `sendMessage` with chat and text; reply targets that message; empty text rejected before TDLib; attachments rejected whole; exactly 4096 characters as one message; over the limit split into consecutive messages; the echo of a 4096-character message delivered whole; `send_typing`; a command after `stop()` began never reaches the client; a rejected `sendMessage` logged with trace, chat and code; a delivery outcome logged under the trace it was sent with; send outcomes counted) and `tests/test_ratelimit.cpp` (contact burst throttled; quota refills; husband high quota but bounded; sender buckets independent; throttled messages emit no read receipt; `sendMessage` limited per chat; the per-chat quota from `telegram.message_rate`; global ceiling and 429 cooldown). Tags from `docs/DOMAIN_RULES.md`: `RULE-CONTENT-01…06` for outbound, `RULE-RATE-01…07` for the limiters, `RULE-CHAT-06` for the empty-text case.

## Acceptance Criteria

- [ ] The two new files exist; those cases are gone from `test_tg_channel.cpp`; no other case is touched.
- [ ] Each moved case carries the `[RULE-…]` tag(s) of the rule(s) it pins, as uppercase-hyphenated Catch2 tags.
- [ ] The ctest list (`-N`) is identical to the pre-split list captured by 062.
- [ ] `make quick DOMAIN=channel_tg PRESET=clang-22-libcxx-debug` passes.
- [ ] `make gate PRESET=clang-22-libcxx-debug` passes.

## Dependencies

- After 064.

## Deliverable

Two focused outbound/limiter test files with rule tags; the test list unchanged.
