# 113 — channel_tg: contacts and the block list obey an owner command

**Status: decided, not implemented.**

## Why

[MVP Contacts](mvp_contacts.md) § Contact manager turns the audit plumbing of task 112 into real operations: contacts
looked up, added, removed and imported, and the account's own block list managed — each an owner command, each audited,
each through the buckets the channel already owns.

## Acceptance Criteria

1. `channel_tg/src/management/` is a new ladder area inserted before `channel/`; it implements the contact half of
   `IChannelManagement` through the `ITdClient` seam: `getUser`, `getChat`, `addContact`, `deleteContacts`,
   `importContacts`, `getContacts` and the block-list updates, all bounded DTOs, no TDLib object leaving the adapter.
2. The block list is the account's block-list API, never a local list; a block or unblock is visible in Telegram and
   audited.
3. Every operation goes through RULE-ACCESS-08: an owner command, a confirmation for the destructive ones, an
   idempotency key, and one audit row; per-method and per-chat token buckets plus the server's flood-wait delay apply,
   and a flood-wait operation is never retried before the server's delay.
4. `RULE-ACCESS-08` moves from `planned (Contacts, Messages and Groups)` to `implemented` in
   `scripts/gen_domain_rules.py` with its owner and the contact cases pinned and tagged `[RULE-ACCESS-08]`;
   `docs/DOMAIN_RULES.md` is regenerated.
5. Phone numbers, message text and the raw TDLib payload never reach a log or an audit row; the operation, target id
   and result do.
6. `lib/domains/channel_tg/tests/` pins: add and remove round trips, a getContacts rebuild, a block and unblock, a
   missing confirmation refused, a flood wait honoured (no early retry) and a retry-by-key not repeating.
7. `make test PRESET=gcc-15-debug` passes; `make asan && make tsan` passes.
8. `make local-gate PRESET=clang-22-libcxx-debug` → `GATE PASSED`.
9. One commit: `feat(channel_tg): contacts and the block list obey an owner command`, deleting this task file.

## Files

1. `lib/domains/channel_tg/src/management/` (the contact operations and their tests), `lib/domains/channel_tg/CMakeLists.txt`.
2. `lib/core/include/core/channel/management.hpp` (the contact methods).
3. `lib/domains/channel_tg/src/requests/request_tracker.hpp` (the new `RequestKind` entries),
   `src/channel/tg_channel_traffic.cpp` (the dispatch).
4. `scripts/gen_domain_rules.py`, `docs/DOMAIN_RULES.md`, `docs/ARCHITECTURE.md`.

## Dependencies

- After 112.

## Out of scope

- Profile changes — task 114.
- Message operations and file transfer: the Messages phase.
- A local block list: the account's own is the source of truth.
