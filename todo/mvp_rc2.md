# MVP RC 2 — User Management + Moderation

## Goal

The bot can manage contacts, groups, channels, and moderated content through explicit, auditable Telegram userbot commands while preserving rate-limit and permission safeguards.

## Scope

- Contact add/remove/block operations.
- Group and channel join/leave/create/member operations.
- Pin, delete, edit, reply, forward, mute, and moderation operations.
- File upload/download and profile settings.
- Owner confirmation for destructive or privileged actions.

## Modules

### User Manager

- Wrap the pinned TDLib release's generated contact functions for `getUser`, `getChat`, `addContact`, `deleteContacts`, `importContacts`, `getContacts`, and block-list updates. Exact generated names are checked against the pinned headers at implementation time.
- Normalize TDLib responses into typed management responses; never expose TDLib objects to Brain.

### Group / Channel Manager

- Use the pinned TDLib release's generated functions for joining/leaving, new basic/supergroup creation, member lookup/status changes, and public chat/message search; exact generated names are verified against the pinned headers.
- Keep group/channel actions disabled by default until an explicit configuration flag is enabled.

### Message Actions

- Use `pinChatMessage`, `deleteMessages`, `editMessageText`, `forwardMessages`, and `sendMessage` with reply-to metadata.
- Destructive actions require an owner confirmation event with a short-lived nonce and audit record.

### Media Handler and Profile

- Use `uploadFile`, `getFile`, and `getUserProfilePhotos` for media transfer.
- Use `setUsername`, `setBio`, and `setProfilePhoto` for profile changes, subject to explicit owner authorization.

## Observability

- Preserve all previous structured logs, trace ids, health, and metrics.
- Add per-operation counters and latency histograms, flood-wait counters, permission-denied counters, media transfer bytes, and confirmation expiry counts.
- Add `TELEGRAM_RATE_LIMIT`, `PERMISSION_DENIED`, `CONFIRMATION_REQUIRED`, `CONFIRMATION_EXPIRED`, `INVALID_OPERATION`, and `MEDIA_TRANSFER_FAIL` codes.
- Audit actor, operation, target type/id, confirmation id, result, and trace id; redact phone numbers and message text.

## Technical Decisions

1. All management remains inside the Telegram Channel adapter and is reached through typed commands; Brain never calls TDLib directly.
2. Use TDLib's current function names and exact generated object types. The implementation verifies the installed TDLib headers at build time because function signatures can vary between pinned releases.
3. Apply a per-method and per-chat token bucket plus TDLib flood-wait pauses. Never retry a flood-wait operation before the server-provided delay.
4. Contacts, joins, profile changes, message deletion, moderation, and file operations require an owner command; destructive/privileged operations require a second explicit confirmation.
5. TDLib session files remain in the 0700 `data/tdlib_db` volume. Credentials and QR links never enter logs or audit records.
6. Management commands carry `trace_id`, actor id, target id, and an idempotency key so retries cannot repeat a destructive operation.
7. Groups and channels are *answered* only behind an explicit `telegram.*` setting that is off by default: a reply in a group is a broadcast and never an accident (RULE-CHAT-12). Management operations on them (decisions 1–6) are owner commands regardless of that setting.

## Target Modules & Interfaces

- **Management**: `IChannelManagement` with typed operations for contacts, groups/channels, messages, media, and profile.
- **Commands/responses**: `AddContactCommand`, `DeleteMessagesCommand`, `SetChatMemberStatusCommand`, `UploadMediaCommand`, `ManagementResponse`, `ConfirmationRequiredEvent`.
- **Channel**: Telegram `UserManager`, `GroupManager`, `MessageActions`, `MediaHandler` implementations around `TdClient::send_query`.
- **Persistence**: `management_audit` and `pending_confirmations` tables with idempotency/expiry indexes.
- **Metrics/tests**: fake TDLib query results, flood waits, permission checks, confirmation expiry, idempotency, and media transfer failure tests.

## Success Criteria

- [ ] Bot can add/remove contacts.
- [ ] Bot can block/unblock users through the configured block-list API.
- [ ] Bot can join/leave groups and channels when enabled.
- [ ] Bot can pin/delete/edit/reply/forward messages with required confirmation.
- [ ] Bot can upload/download files and manage its profile.
- [ ] Bot handles Telegram rate limits and flood waits correctly.
- [ ] All operations are auditable, permission-checked, idempotent, and stable.
