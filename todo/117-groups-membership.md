# 117 — channel_tg: the bot joins, leaves and creates groups on an owner command

**Status: decided, not implemented.**

## Why

[MVP Groups](mvp_groups.md) § Membership makes the bot reachable in more than one conversation: join, leave, create a
basic group or supergroup, and discover a public one — each an owner command, creation and other irreversible steps
confirmation-gated.

## Acceptance Criteria

1. `joinChat`, `leaveChat`, `createNewBasicGroupChat`, `createNewSupergroupChat` are `IChannelManagement` operations
   executed only by `channel_tg` in the `management/` area, through the `ITdClient` seam.
2. Join and leave are reversible and owner-command gated without a confirmation; creation is destructive and requires
   the confirmation nonce and one audit row.
3. Public discovery uses `searchPublicChats` and returns bounded DTOs (≤20 titles and metadata), never TDLib objects
   and never message text.
4. `group_ops_total{op,status}` and `group_membership_changes_total` are served on `/metrics` with bounded labels;
   `PERMISSION_DENIED`, `TELEGRAM_RATE_LIMIT` and `INVALID_OPERATION` are reused.
5. The per-method and per-chat buckets and the server's flood-wait delay apply to every call, as in task 113.
6. `lib/domains/channel_tg/tests/` pins: a join/leave round trip, a creation refused without the confirmation and
   audited once with it, a search returning bounded results, and a flood wait honoured.
7. `make test PRESET=gcc-15-debug` passes; `make asan && make tsan` passes.
8. `make local-gate PRESET=clang-22-libcxx-debug` → `GATE PASSED`.
9. One commit: `feat(channel_tg): the bot joins, leaves and creates groups on an owner command`, deleting this task
   file.

## Files

1. `lib/domains/channel_tg/src/management/` (membership and search, with tests).
2. `lib/core/include/core/channel/management.hpp` (the operations), `src/requests/request_tracker.hpp`,
   `lib/domains/channel_tg/CMakeLists.txt`.
3. `lib/core/include/core/telemetry/itelemetry.hpp`, `lib/infra/telemetry/src/metrics.cpp`.
4. `scripts/gen_domain_rules.py` (extend RULE-ACCESS-08's pins), `docs/DOMAIN_RULES.md`, `docs/ARCHITECTURE.md`.

## Dependencies

- After 116.

## Out of scope

- Moderation and group answering — task 118.
- A local directory of joined groups: Telegram is the source of truth.
