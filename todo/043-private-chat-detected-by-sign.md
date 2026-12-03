# 043 — Private chats are identified by the sign of the chat id

- **Priority:** Low
- **Category:** Correctness

## Affected files & line numbers

- `lib/channel_tg/src/tg_channel.cpp:313-318` — `if (msg.chat_id_ <= 0) → not private`.
- `lib/channel_tg/src/tg_channel.cpp:458` — `evt.message.is_private_chat = true` unconditionally.
- `lib/channel_tg/tests/test_message_filter.cpp:48-52` — the "test" of this rule.
- `docs/PROJECT_CONTEXT.md:66` (decision 2), `docs/mvp_alpha1.md:61` — the contract is `chatTypePrivate`.

## Problem

The filter relies on an undocumented property of TDLib's current id encoding instead of the chat's type. The encoding also puts chats with bots and with deleted accounts in the positive range; whether those should be answered is decided nowhere.

## Risk

A change in TDLib's id scheme silently changes which chats are answered; bot-to-bot reply loops are possible if a bot is in the contact list.

## Acceptance Criteria

- [ ] Chat type comes from TDLib (`updateNewChat` cache or `getChat`), and only `chatTypePrivate` is accepted; an unknown chat is rejected until its type is known.
- [ ] Messages from users whose type is bot or deleted are rejected (or the opposite decision is recorded in the design document).
- [ ] Tests cover private, basic group, supergroup, secret chat, and bot peers using synthetic chat objects.
