# 112 — core,storage: management is audited and confirmations expire

**Status: decided, not implemented.**

## Why

A destructive Telegram operation must be auditable and must be impossible to repeat by a retry.
[MVP Contacts](mvp_contacts.md) § Policy gives the channel one typed management contract, a two-step confirmation
with a nonce and an expiry, and an audit row per operation — all in the one database, behind a `core` seam.

## Acceptance Criteria

1. `core/channel/management.hpp` declares `IChannelManagement` with typed operations (the contract; the per-operation
   methods arrive with their phases) and the confirmation flow types; TDLib objects never appear in it.
2. `core::IAuditStore` is declared in `core` and implemented in `lib/infra/storage`; the next free migration file
   creates `management_audit` and `pending_confirmations` exactly as [MVP Contacts](mvp_contacts.md) § Target Modules
   describes, and its `down` drops both.
3. A destructive or privileged operation requires a second explicit confirmation: a nonce with a short expiry,
   consumed once and audited; a missing nonce is `CONFIRMATION_REQUIRED`, an expired one `CONFIRMATION_EXPIRED`, and
   a malformed operation `INVALID_OPERATION`.
4. Every call carries `trace_id`, actor, target and an idempotency key; a repeated key returns the recorded outcome
   instead of running the operation again, and the audit row is written once.
5. `management_ops_total{op,status}`, `permission_denied_total` and `flood_wait_total` are served on `/metrics` with
   bounded enum labels; the audit records the actor, operation, target type and id, confirmation id, result and
   `trace_id`, and redacts phone numbers and message text.
6. The store's failures are one `Error`; an audit write that fails does not silently let a destructive operation
   through — the operation is reported as failed.
7. `lib/infra/storage/tests/` and `lib/domains/channel_tg/tests/` pin the confirmation expiry, the one-time consumption,
   the idempotent replay and the audit redaction, against a fixture database and the fake client.
8. `make test PRESET=gcc-15-debug` passes; `make asan && make tsan` passes (the store's mutex and the replay cache).
9. `make local-gate PRESET=clang-22-libcxx-debug` → `GATE PASSED`.
10. One commit: `feat(core,storage): management is audited and confirmations expire`, deleting this task file.

## Files

1. `lib/core/include/core/channel/management.hpp`, `lib/core/include/core/storage/audit_store.hpp`.
2. `lib/infra/storage/src/migrations/` — the two tables; `lib/infra/storage/src/migrator.cpp`, the audit store
   implementation and its factory.
3. `lib/core/include/core/telemetry/itelemetry.hpp`, `lib/infra/telemetry/src/metrics.cpp`;
   `lib/core/include/core/error.hpp`, `lib/core/src/error.cpp`.
4. `lib/infra/storage/tests/`, `lib/domains/channel_tg/tests/` (the confirmation cases).
5. `docs/MEMORY.md` (the tables), `docs/ARCHITECTURE.md`, `docs/RUNTIME.md`.

## Dependencies

- After 111.

## Out of scope

- The operations themselves — tasks 113 and 114, then Messages and Groups.
- A confirmation UI beyond the typed command: the owner command is the confirmation.
