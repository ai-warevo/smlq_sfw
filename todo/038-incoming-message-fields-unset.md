# 038 — `IncomingMessage::received_at` and `is_self` are never populated

- **Priority:** Medium
- **Category:** Correctness / Contract

## Affected files & line numbers

- `lib/channel_tg/src/tg_channel.cpp:448-458` — sets `chat_id`, `message_id`, `sender_user_id`, `text`, `is_private_chat`; nothing else.
- `lib/core/include/core/channel/message.hpp:23-32` — `received_at` (default: epoch), `attachments`, `is_self`.
- `lib/channel_tg/src/tg_channel.cpp:452-456` — `sender_user_id` stays `0` for non-user senders.
- `lib/channel_tg/tests/test_tg_channel.cpp:146-156` — does not assert the missing fields.

## Problem

Every published event carries `received_at == 1970-01-01T00:00:00Z` although TDLib supplies `message::date_`. Subscribers cannot tell "unset" from a real value. The field is the ordering and retention key of the planned memory store (`docs/PROJECT_CONTEXT.md:216`, decision 16), so the first consumer will persist epoch timestamps. `is_self` is always `false` by omission rather than by decision, and `is_private_chat` is hard-coded `true`.

## Risk

Corrupt timestamps in stored history as soon as Beta 1 lands; latent misuse of fields that look meaningful.

## Acceptance Criteria

- [ ] `received_at` is set from `message::date_` (UTC); a test asserts it.
- [ ] `is_self` and `is_private_chat` are derived from the message, or removed from the struct until a producer sets them.
- [ ] `attachments` is removed until a phase produces it, or documented as always empty in Alpha 1.
- [ ] An event with `sender_user_id == 0` is never published (follows from task 001).
