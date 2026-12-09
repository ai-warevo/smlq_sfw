# 083 — platform: the configuration file is watched

**Status: decided, not implemented.**

## Why

[MVP Live reload](mvp_reload.md) § Watcher needs the one OS primitive the repository does not have: a way to be told
that `config.json` changed. It is a `platform` trio like every other OS primitive (inotify on POSIX,
`ReadDirectoryChangesW` on Win32), it links nothing and logs nothing, and the caller decides what an event means.

## Acceptance Criteria

1. `include/platform/file_watch.hpp` declares `FileWatch` with a `poll(timeout)` that returns the events since the
   last call (created/renamed/replaced/overflow — at least one "the file changed" event and a distinct "the watch is
   broken" one), and a factory that returns a watch for a path, or an Error.
2. `src/posix/file_watch.cpp` implements it with inotify: no fd leak across repeated create/destroy, the watch follows a
   rename or an atomic replace of the watched *file* (the directory is watched, the name filtered), and a full event
   queue is reported, never silently dropped.
3. `src/win32/file_watch.cpp` implements the same contract with `ReadDirectoryChangesW`; since it is not exercised on
   the real OS here, a half that cannot work is a fail-closed stub returning the broken-watch Error, with a
   `ponytail:` note naming the ceiling and the upgrade path.
4. `platform` still links nothing `smlq_sfw::`, includes no domain header and never logs: no `telemetry/logger.hpp`
   include in either half.
5. `lib/shared/platform/tests/` pins the POSIX half under `if(BUILD_TESTING AND NOT WIN32)` (never `#ifndef _WIN32`
   inside a test): a file rewrite, an atomic rename over the target and the timeout returning no events.
6. The module's `CMakeLists.txt` lists the new sources and its POSIX/Win32 halves the way the other trios are
   selected; `make test PRESET=gcc-15-debug` passes.
7. `make local-gate PRESET=clang-22-libcxx-debug` → `GATE PASSED`.
8. One commit: `feat(platform): the configuration file is watched`, deleting this task file.

## Files

1. `lib/shared/platform/include/platform/file_watch.hpp`.
2. `lib/shared/platform/src/posix/file_watch.cpp`, `lib/shared/platform/src/win32/file_watch.cpp`.
3. `lib/shared/platform/CMakeLists.txt`, `lib/shared/platform/tests/` (the POSIX case).
4. `docs/CODING_CONVENTIONS.md` only if the primitive needs a new compiler-specific note; otherwise no doc change.

## Dependencies

- None.

## Out of scope

- The reload policy: debounce, validation, the swap and the reloadable set are task 084.
- Watching more than one file, or a directory tree.
