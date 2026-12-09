# 115 — channel_tg: destructive message operations are confirmation-gated

**Status: decided, not implemented.**

## Why

[MVP Messages](mvp_messages.md) § Message operations makes the bot able to pin, delete, edit, forward and reply on an
owner command — every destructive operation through the confirmation and audit path of the Contacts phase, so a
retried command cannot delete twice.

## Acceptance Criteria

1. `IChannelManagement` gains the message operations (`pinChatMessage`, `deleteMessages`, `editMessageText`,
   `forwardMessages`, `sendMessage` with reply-to metadata) implemented only by `channel_tg` in the `management/`
   area; each is a separately typed command, so a caller cannot forget the confirmation.
2. Every operation carries the target chat and message ids and validates them against the triggering chat's scope: an
   operation naming another chat is `INVALID_OPERATION`, never executed.
3. A destructive operation (delete, an edit over someone else's message where Telegram allows, a forward with an
   unexpected target) requires the confirmation nonce and writes one audit row; a repeated idempotency key returns the
   recorded outcome and never runs again.
4. The operation's text and its targets' content never reach a log; the operation, the ids and the result do.
5. `message_ops_total{op,status}` and `confirmation_expiry_total` are served on `/metrics` with bounded labels;
   `CONFIRMATION_REQUIRED`/`CONFIRMATION_EXPIRED` are reused from task 112.
6. `lib/domains/channel_tg/tests/` pins: each operation on an owner command, the scope refusal, a missing/expired
   confirmation, a retry-by-key not repeating, and the audit row once.
7. `make test PRESET=gcc-15-debug` passes; `make asan && make tsan` passes.
8. `make local-gate PRESET=clang-22-libcxx-debug` → `GATE PASSED`.
9. One commit: `feat(channel_tg): destructive message operations are confirmation-gated`, deleting this task file.

## Files

1. `lib/domains/channel_tg/src/management/` (the message operations and their tests).
2. `lib/core/include/core/channel/management.hpp` (the operations and their commands),
   `lib/domains/channel_tg/CMakeLists.txt`, `src/requests/request_tracker.hpp`.
3. `lib/core/include/core/telemetry/itelemetry.hpp`, `lib/infra/telemetry/src/metrics.cpp`.
4. `scripts/gen_domain_rules.py` (extend RULE-ACCESS-08's pins), `docs/DOMAIN_RULES.md`, `docs/ARCHITECTURE.md`.

## Dependencies

- After 114.

## Out of scope

- File upload and download — task 116.
- The bot's own replies: a live reply is several ordinary sends (task 102), and the bot never edits a message it sent.
