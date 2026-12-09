# 120 — storage: backups rotate nightly and verify

**Status: decided, not implemented.**

## Why

One SQLite file holds the whole character, and a corrupt or missing backup turns a bad day into a lost relationship.
[MVP Release](mvp_release.md) § Technical Decisions 3 fixes daily and weekly rotation with an integrity check and a
restore drill, so the backup is proven before it is needed.

## Acceptance Criteria

1. A nightly job on an injected clock copies the database into the backup directory on the data volume, using
   SQLite's own backup API (or `VACUUM INTO`) rather than a byte copy of a file with a live WAL.
2. Rotation keeps seven daily and four weekly backups and deletes only what it produced; a failed copy leaves the
   previous rotation untouched, and free space is checked before a copy starts (a `Warn` and a skip at the ceiling).
3. Every backup is integrity-checked (`PRAGMA integrity_check`) before it replaces the newest slot; a failed check is
   `MEMORY_SCHEMA_ERROR` and the backup is not counted as valid.
4. A restore drill test copies a backup into a temporary directory, opens it through the store, and reads the
   conversation back; the same drill is the documented Restore command in [DEPLOYMENT](../docs/DEPLOYMENT.md).
5. The job is started and cancelled with the run, like retention, and its schedule is `platform::local_calendar`-based
   so it does not depend on the host's UTC offset.
6. The `storage` config section gains only what the job reads (a backup directory, if not the data volume's default);
   any key added arrives by the documented procedure in [CONFIGURATION § Adding a setting](../docs/CONFIGURATION.md).
7. `app/tests/` pins the rotation counts on an injected clock, the skip at the ceiling, the failed copy leaving the
   previous rotation, the integrity failure and the restore drill.
8. `docs/DEPLOYMENT.md` describes backup and restore; `docs/MEMORY.md` names the one file the backup is.
9. `make test PRESET=gcc-15-debug` passes; `make asan && make tsan` passes.
10. `make local-gate PRESET=clang-22-libcxx-debug` → `GATE PASSED`.
11. One commit: `feat(storage): backups rotate nightly and verify`, deleting this task file.

## Files

1. `app/src/wiring/backup.{hpp,cpp}` (the job), `app/src/wiring/graph.{hpp,cpp}`, `app/src/runtime.cpp`.
2. `lib/core/include/core/config/storage.hpp`, `lib/core/src/config/storage.cpp` (only if a key is added),
   `config.json.example`, `lib/core/tests/config_test.cpp`.
3. `app/tests/`, `docs/DEPLOYMENT.md`, `docs/MEMORY.md`.

## Dependencies

- After 119.

## Out of scope

- Incremental or off-host backups: the rotation is local and the operator copies it.
- A restore UI: the documented command is the drill.
