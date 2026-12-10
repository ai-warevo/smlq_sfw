# MVP Contacts

## Goal

The bot manages contacts, the block list and its own profile through explicit, auditable commands — an owner request, a second confirmation for anything irreversible, and one typed response.

## Scope

- Contact lookup, add, remove and import.
- The block list.
- Profile changes: username, bio, profile photo.

## Modules

### Contact manager

- `IChannelManagement` in `core`, with typed operations; implemented in `channel_tg` around `TdClient::send_query` — the exact pinned TDLib function names are checked against the installed headers at implementation time.
- `getUser`, `getChat`, `addContact`, `deleteContacts`, `importContacts`, `getContacts` and the block-list updates; TDLib objects never leave the adapter.
- The block list is the account's block-list API, not a local list.

### Profile

- `setUsername`, `setBio` and `setProfilePhoto`, authorised by an owner command; the photo upload uses the media transfer of this phase.
- A profile change is one operation with one response, never a sequence Brain composes itself.

### Policy

- `RULE-ACCESS-08`: every management operation requires an owner command, and a destructive or privileged one a second explicit confirmation with a short-lived nonce and an audit record.
- Per-method and per-chat token buckets plus TDLib flood-wait pauses; a flood-wait operation is never retried before the server-provided delay.
- Commands carry `trace_id`, actor, target and idempotency key, so a retry cannot repeat a destructive operation.
- The operations are registered as tools in the `domains/tools` registry through `core::IChannelManagement`, and the
  tool path and the owner command path are the same code.

## Observability

- Add `management_ops_total{op,status}`, `management_latency_seconds`, `flood_wait_total` and `permission_denied_total`.
- Add `TELEGRAM_RATE_LIMIT`, `PERMISSION_DENIED`, `CONFIRMATION_REQUIRED`, `CONFIRMATION_EXPIRED` and `INVALID_OPERATION`.
- Audit actor, operation, target type/id, confirmation id, result and trace id; redact phone numbers and message text.

## Technical Decisions

1. Management stays inside the Telegram channel and is reached through typed commands; Brain never calls TDLib.
2. Two-step confirmation for anything irreversible or privileged: a nonce and an expiry, both audited.
3. The channel owns the buckets and the flood pause, because only it sees the server's answer.
4. Idempotency keys make an at-least-once retry safe for every operation, including the destructive ones.
5. Audit and confirmations are storage, not Telegram state: `core::IAuditStore` (implemented by `lib/infra/storage`, in `state.sqlite3`) is the channel's only database seam, and the channel never touches `IMemoryStore`.

## Target Modules & Interfaces

- **Management**: `IChannelManagement`, `AddContactCommand`, `ManagementResponse`, `ConfirmationRequiredEvent`.
- **Channel**: `channel_tg/src/management/` (a new area before `channel/`), the operations and the audit sink.
- **Tables**: `management_audit`, `pending_confirmations`, in `state.sqlite3` ([Memory § Schema](../docs/MEMORY.md#schema)) through a `core::IAuditStore` implemented by `lib/infra/storage`; the channel never touches `IMemoryStore`.
- **Metrics/tests**: permission checks, confirmation expiry, idempotency, flood waits, block-list round trip.

## Success Criteria

- [ ] The bot adds and removes contacts on an owner command.
- [ ] The bot blocks and unblocks through the configured block-list API.
- [ ] The bot changes its username, bio and profile photo with confirmation and audit.
- [ ] Telegram rate limits and flood waits are honoured, not retried blindly.
