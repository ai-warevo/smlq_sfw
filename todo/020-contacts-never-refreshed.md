# 020 — The contact allowlist is loaded once and never updated

- **Priority:** Medium
- **Category:** Security / Access control

## Affected files & line numbers

- `lib/channel_tg/src/tg_channel.cpp:249-254` — `load_contacts()` is called once, on `authorizationStateReady`.
- `lib/channel_tg/src/tg_channel.cpp:400-403` — the single `getContacts` request.
- `lib/channel_tg/src/tg_channel.cpp:413-425` — ids are only ever inserted.
- `lib/channel_tg/src/tg_channel.cpp:388-397` — `updateUser` falls into the "unhandled update" branch.

## Problem

Removing a contact in Telegram does not revoke access until the process restarts; adding one does not grant it. TDLib reports contact changes through `updateUser` (`user::is_contact_`), which the dispatcher ignores. The set is also never cleared on re-authorisation, so ids from a previous `authorizationStateReady` survive.

## Risk

Access revocation — the security-relevant direction — silently does not take effect for the lifetime of the process, which is intended to run for weeks.

## Acceptance Criteria

- [ ] `updateUser` adds or removes the user id according to `is_contact_`; the husband id is never removed.
- [ ] The allowlist is rebuilt from scratch on every `authorizationStateReady`.
- [ ] Changes are logged at `Debug` (user id, added/removed, new size).
- [ ] Tests: a contact removed via `updateUser` is rejected afterwards; a contact added via `updateUser` is accepted; the husband survives an `is_contact_ = false` update.
