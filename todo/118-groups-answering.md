# 118 — channel,config: groups are answered only behind the setting

**Status: decided, not implemented.**

## Why

A reply in a group is a broadcast, and a moderator action is destructive.
[MVP Groups](mvp_groups.md) § Answering in groups and § Member status keep the two permissions apart: answering needs
an explicit, off-by-default setting; moderation needs the confirmation path and refuses the husband and any chat the
bot does not administer.

## Acceptance Criteria

1. `setChatMemberStatus` with restrict or administrator status objects is an `IChannelManagement` operation
   implemented in `channel_tg`; mute and ban are confirmation-gated and audited, and a non-admin target is
   `INVALID_OPERATION` before the request.
2. The bot refuses to moderate the husband and refuses to act on a chat it is not an administrator of, with the rule
   named in the refusal (`RULE-ACCESS-08`'s owner is the management path).
3. `RULE-CHAT-12` moves from `planned (Groups)` to `implemented`: groups and channels are answered only behind
   `telegram.answer_groups` (false), and the filter accepts a group message only when it is set; the rule's owner and
   pinned case tagged `[RULE-CHAT-12]` land here, and `docs/DOMAIN_RULES.md` is regenerated.
4. `telegram.answer_groups` arrives by the procedure in [CONFIGURATION § Adding a setting](../docs/CONFIGURATION.md),
   and `config.json.example` carries `false`; the setting affects answering only, never management.
5. `permission_denied_total` counts the refusals; the moderation path logs the chat, the member and the operation,
   never message content.
6. `lib/domains/channel_tg/tests/` pins: a group message dropped by default, answered when the setting is on, a
   moderation of the husband refused, a non-admin chat refused, and mute/ban with the confirmation and the audit.
7. `make test PRESET=gcc-15-debug` passes; `make asan && make tsan` passes.
8. `make local-gate PRESET=clang-22-libcxx-debug` → `GATE PASSED`.
9. One commit: `feat(channel,config): groups are answered only behind the setting`.
10. The same commit closes the phase: delete `todo/mvp_groups.md` and move its row in [ROADMAP](../docs/ROADMAP.md)
    from Planned to Delivered with the one-line summary.

## Files

1. `lib/domains/channel_tg/src/management/` (moderation and tests),
   `lib/domains/channel_tg/src/inbound/inbound_policy.{hpp,cpp}` (the group branch).
2. `lib/core/include/core/config/telegram.hpp`, `lib/core/src/config/telegram.cpp`, `config.json.example`,
   `lib/core/tests/config_test.cpp`.
3. `scripts/gen_domain_rules.py`, `docs/DOMAIN_RULES.md`, `docs/CONFIGURATION.md`, `docs/ARCHITECTURE.md`.
4. `docs/ROADMAP.md`, `todo/mvp_groups.md` (deleted).

## Dependencies

- After 117.

## Out of scope

- Channel (broadcast) administration beyond answering: the same rule and path, no extra feature.
- Answering a group as the bot's own persona at scale: the setting is the only switch.
