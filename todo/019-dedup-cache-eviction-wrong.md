# 019 — Dedup cache evicts the smallest key instead of the oldest entry

- **Priority:** Medium
- **Category:** Correctness

## Affected files & line numbers

- `lib/channel_tg/src/tg_channel.cpp:346-359` — insert into `seen_messages_`, then `erase(begin())` when the size exceeds 128.
- `lib/channel_tg/src/tg_channel.cpp:500-501` — `std::set<std::pair<ChatId, MessageId>>`, declared `mutable` and modified from the `const` predicate `accept_message`.
- `lib/channel_tg/tests/test_tg_channel.cpp:133-137` — the bounded-cache test uses one chat with ascending ids, the only pattern that hides the defect.
- `docs/PROJECT_CONTEXT.md:65` (decision 5), `docs/mvp_alpha1.md:62` — specify a 128-entry cache with a 10-minute TTL, and a second idempotency guard in Brain.

## Problem

`std::set` is ordered by `(chat_id, message_id)`, so `begin()` is the smallest key, not the first inserted. With the cache full of entries from chat 500, a message from chat 100 is inserted and immediately erased by the same call; its duplicate delivery is then accepted and answered twice. The chat with the smallest id therefore has no dedup protection once the cache is full, while entries of high-id chats are never evicted.

There is no TTL, and Brain has no idempotency cache at all, although the design calls both guards "required".

A predicate named `accept_message` that is `const` yet records state also makes the test hook `accept()` (`:173`) change behaviour of later calls.

## Risk

Double replies to the same message under multi-chat load; behaviour that depends on numeric chat ids and is therefore hard to reproduce.

## Acceptance Criteria

- [ ] Eviction is by insertion order (FIFO or LRU) with a 128-entry bound and a 10-minute TTL driven by an injected clock.
- [ ] Recording a message as seen is a separate, non-`const` step from the pure filter decision.
- [ ] Tests: 129 distinct keys spread over several chats, including a new key smaller than all cached ones, then assert the newest key is still detected as a duplicate; TTL expiry test with a fake clock.
- [ ] Either Brain implements the idempotency guard from decision 5 or the design documents are updated to state that the channel guard is the only one.
