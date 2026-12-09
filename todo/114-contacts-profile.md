# 114 — channel_tg: the profile changes on an owner command

**Status: decided, not implemented.**

## Why

A profile change is one privileged operation with one audit row, not a sequence Brain composes from smaller calls.
[MVP Contacts](mvp_contacts.md) § Profile: username, bio and profile photo, each behind the owner command and the
confirmation path of task 112.

## Acceptance Criteria

1. `setUsername`, `setBio` and `setProfilePhoto` are `IChannelManagement` operations executed only by `channel_tg` in
   the `management/` area; the profile photo uses the media upload of task 104 (the same bounded transfer), and the
   whole change is one operation with one response.
2. Each operation requires an owner command and a confirmation where it is privileged, consumes its nonce once, and
   writes exactly one audit row; a failed operation leaves the profile unchanged and is reported with its code.
3. A refused or invalid value (an empty or invalid username, an oversized bio, a missing photo file) is
   `INVALID_OPERATION` before anything is sent to Telegram, and the message names the field, never its value.
4. The username, bio text and photo bytes never reach a log; the operation, the target and the result do.
5. `permission_denied_total` and `management_ops_total{op,status}` count the refusals and the operations with bounded
   labels.
6. `lib/domains/channel_tg/tests/` pins: each operation on an owner command, a missing/expired confirmation refused,
   an invalid value refused before the request, and the audit row written once.
7. `make test PRESET=gcc-15-debug` passes; `make asan && make tsan` passes.
8. `make local-gate PRESET=clang-22-libcxx-debug` → `GATE PASSED`.
9. One commit: `feat(channel_tg): the profile changes on an owner command`.
10. The same commit closes the phase: delete `todo/mvp_contacts.md` and move its row in [ROADMAP](../docs/ROADMAP.md)
    from Planned to Delivered with the one-line summary.

## Files

1. `lib/domains/channel_tg/src/management/` (the three operations and their tests).
2. `lib/core/include/core/channel/management.hpp` (the profile methods), `lib/domains/channel_tg/CMakeLists.txt`.
3. `scripts/gen_domain_rules.py` only if the profile cases extend RULE-ACCESS-08's pin list;
   `docs/DOMAIN_RULES.md` regenerated if it changes.
4. `docs/ROADMAP.md`, `todo/mvp_contacts.md` (deleted).

## Dependencies

- After 113.

## Out of scope

- Changing another account's profile: Telegram does not allow it.
- The tool path for these operations: the owner command is the only caller this phase needs.
