# 070 — Move the roster and the dedup cache out

## Context

The inbound filter consults four facts TDLib told the channel, and not the id's shape: what kind of chat it is (`chat_types_`, from `updateNewChat`), what kind of user the sender is (`user_types_`, from `updateUser`), who is on the allowlist (`contact_user_ids_`: the husband from construction plus the contacts, rebuilt on every `getContacts` answer and kept current by `updateUser.is_contact`, the husband pinned) and the account's own id (`self_user_id_`, from `getMe`). The dedup cache (`seen_messages_`: the last 128 published `(chat_id, message_id)` for 10 minutes on the injected clock) sits beside them.

All of it is written and read on the receive thread only, with no lock, and the TDLib-id-to-kind translation (`chatTypePrivate::ID → "private"` and friends) is the only place TDLib is needed. That makes a `Roster` and a `SeenMessages` unit straightforward: the channel remembers what TDLib said, the unit decides what that means.

## Scope

Extract to `lib/domains/channel_tg/src/`:
- `roster.{hpp,cpp}` — `enum class ChatKind : std::int32_t { private_chat, basic_group, supergroup, secret, unknown }` and `enum class SenderKind { regular, bot, deleted, unknown }`, `kind_name()` for the log, `remember_chat(ChatId, ChatKind)`, `remember_user(UserId, SenderKind)`, `chat_kind(ChatId) -> std::optional<ChatKind>`, `sender_kind(UserId) -> std::optional<SenderKind>`, `apply_contact(UserId, bool is_contact) -> ContactChange { none, added, removed }` with the husband pinned and unknown users ignored, `rebuild_contacts(ids, husband)`, `is_admitted(UserId)`, `set_self(UserId)` / `self()`.
- `seen_messages.hpp` — `SeenMessages` with `contains(ChatId, MessageId, now) -> bool` and `record(ChatId, MessageId, now)`, the 128 bound and the 10-minute TTL inside.

The channel translates the TDLib ids to the enums and logs the existing `Debug` lines (`contact added user=… allowlist_size=…`, `contact removed …`) from the `ContactChange` it gets back; the filter log lines keep their current wording, so the existing log assertions hold.

## Acceptance Criteria

- [ ] The two units exist under `src/`, each with a hand-written include guard and a one-line responsibility comment.
- [ ] `tg_channel.cpp` no longer defines `chat_types_`, `user_types_`, `contact_user_ids_`, `self_user_id_` (as a filter fact), `seen_messages_`, `remember_chat`, `remember_user`, `apply_contact`, `is_duplicate` or `record_seen`; the log lines `contact added`, `contact removed`, `filter drop — …` are byte-identical to before the change.
- [ ] A new `tests/test_roster.cpp` pins RULE-ACCESS-01…05 and RULE-CHAT-08: the husband admitted from construction and pinned against removal, `husband_user_id = 0` pins nobody, default deny, rebuild from scratch with the husband first, a contact added and removed live, and the dedup `contains`/`record` with the TTL and the 128 bound on a manually advanced clock; each case is tagged with its rule ID.
- [ ] The roster and the cache have no TDLib, bus, telemetry or logger dependency; time comes only as a parameter.
- [ ] The 79 integration cases are unchanged and pass.
- [ ] `lib/domains/channel_tg/CMakeLists.txt` lists the new sources with the dependency boundaries intact.
- [ ] `make quick DOMAIN=channel_tg PRESET=clang-22-libcxx-debug` passes.
- [ ] `make gate PRESET=clang-22-libcxx-debug` passes.
- [ ] CMake and `.cpp` changed: `make test PRESET=gcc-15-debug` passes.

## Dependencies

- After 069.

## Deliverable

`Roster` and `SeenMessages` as private units, their unit tests, and `TgChannel` using them.
