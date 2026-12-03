# 016 — TDLib session database is unencrypted and created with default permissions

- **Priority:** Medium
- **Category:** Security / Data at rest

## Affected files & line numbers

- `lib/channel_tg/src/tg_channel.cpp:197-212` — `setTdlibParameters` is sent without `database_encryption_key_`.
- `lib/channel_tg/src/tg_channel.cpp:81` — `std::filesystem::create_directories(config_.tdlib_db_path)` with umask-default permissions.
- `lib/core/include/core/config.hpp:18-25` — no field for an encryption key.
- `docs/PROJECT_CONTEXT.md:99` (decision 35) — requires "file permissions 0700 for TDLib/session data".

## Problem

`td.binlog` in the session directory holds the authorisation key of the Telegram account. It is stored in clear text, and the directory is created with whatever the process umask allows (typically 0755).

## Risk

Any local user, backup, or volume snapshot that can read the directory obtains a working session for the account (full account access without code or 2FA).

## Acceptance Criteria

- [ ] The session directory is created with mode 0700; if it already exists with group/other access the process logs a `Warn` and tightens the mode, or refuses to start.
- [ ] An optional encryption key is read from the environment or a secret file and passed as `database_encryption_key_`; the key is never logged.
- [ ] Changing or supplying a key for an existing database is handled explicitly (clear error message, documented migration step).
- [ ] A unit test asserts the directory mode after `start()` on POSIX.
