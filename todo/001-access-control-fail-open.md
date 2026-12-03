# 001 — Sender allowlist fails open while the contact set is empty

- **Priority:** Critical
- **Category:** Security / Access control

## Affected files & line numbers

- `lib/channel_tg/src/tg_channel.cpp:320-329` — the contact check is skipped when `contact_user_ids_.empty()`, and is applied only to `messageSenderUser` senders.
- `lib/channel_tg/src/tg_channel.cpp:249-254` — `is_authorized_` becomes `true` and updates start flowing before the `getContacts` response exists.
- `lib/channel_tg/src/tg_channel.cpp:413-425` — the husband id is inserted only when a `td_api::users` response arrives.
- `lib/channel_tg/src/tg_channel.cpp:426-429` — a failed `getContacts` is only logged; the set stays empty for the whole process lifetime.
- `lib/channel_tg/src/tg_channel.cpp:497-498` — member comment documents "empty until getContacts resolves".
- `lib/channel_tg/tests/test_tg_channel.cpp:96-98` — test asserts that an unknown sender **is accepted** while contacts are empty.
- `lib/channel_tg/tests/test_tg_channel.cpp:138-143` — test asserts that a non-user sender bypasses the contact filter.
- `README.md:83` — the contract being violated: "only the husband and saved Telegram contacts can message the bot. Everyone else is silently blocked."

## Problem

`accept_message()` enforces the allowlist only when the set is non-empty:

```cpp
if (!contact_user_ids_.empty() && !contact_user_ids_.contains(sender_uid)) { ... return false; }
```

The set is empty in three reachable situations, and in each of them every private text message from any Telegram user is accepted, marked as read, and answered:

1. Between `authorizationStateReady` and the arrival of the `getContacts` response.
2. Permanently, when `getContacts` returns a `td_api::error` (network error, flood wait) — there is no retry.
3. Permanently, when the account has zero contacts and `husband_user_id == 0` (unset, unparsable — see tasks 002 and 013).

In addition, a sender that is not a `messageSenderUser` skips the check entirely, and the tests lock both behaviours in as expected.

## Risk

- Any stranger can drive the userbot: read receipts leak that the account is live, replies are sent from a personal Telegram account, and later phases (LLM, memory, image generation, NSFW access for the owner) inherit an open door.
- The failure is silent: nothing above `Trace` is logged when the filter is bypassed.
- Unbounded replies to strangers combined with missing rate limiting (task 011) risks a Telegram flood ban of the account.

## Acceptance Criteria

- [x] The allowlist is default-deny: a message is accepted only if its sender is a `messageSenderUser` whose id is the configured husband id or a loaded contact.
- [x] The husband id is placed in the allowlist at construction, not when `getContacts` resolves.
- [x] While contacts are not loaded, only the husband is accepted; everyone else is dropped and the drop is logged.
- [x] A failed `getContacts` keeps the filter closed, is logged at `Error` with a `core::ErrorCode`, and is retried with backoff.
- [x] Non-user senders (`messageSenderChat`) are rejected.
- [x] `test_tg_channel.cpp:96-98` and `:138-143` are replaced by tests asserting rejection; new tests cover: husband accepted before contacts load, stranger rejected before contacts load, stranger rejected after a `getContacts` error, husband id `0` with empty contacts rejects everyone.

## Result

- `TgChannel` constructor seeds the allowlist with `husband_user_id` (when non-zero); `accept_message()` is default-deny and rejects non-`messageSenderUser` senders.
- Drops are logged at `Debug` with sender and `contacts_loaded`.
- A failed `getContacts` is logged at `Error` with `core::ErrorCode::channel_connection_fail` and retried from the receive loop with capped exponential backoff (2s..60s); the filter stays closed meanwhile.
- Tests replaced/added in `lib/channel_tg/tests/test_tg_channel.cpp`. `make format && make build && make test && make lint` pass (43/43).
