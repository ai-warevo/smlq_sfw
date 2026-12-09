# 079 — app: --import-history imports before the bot starts

**Status: decided, not implemented.**

## Why

The importer of task 078 has no caller until the operator can name a file and read the summary.
[MVP History import](mvp_history_import.md) § Technical Decisions 1 makes it a command, not a background job: the
operator picks the export, sees what landed, and only then the channel starts.

## Acceptance Criteria

1. `--import-history <path>` (and `--import-history=<path>`) is parsed in `app/src/cli.cpp`, documented in
   [RUNTIME](../docs/RUNTIME.md) § CLI, and refused with the existing usage error when the file does not exist or is
   unreadable — before TDLib or the channel is touched.
2. `run_configured` gains the path as run options and runs the import after `build_graph` and before
   `channel->start()`, printing one summary record (source, file hash, records and batches imported, quarantined,
   elapsed) and returning the import's exit code on failure without starting the channel.
3. Per imported message the app passes the same embed-and-save routine `MemoryWriter` uses (`remember` in
   `app/src/wiring/memory_writer.cpp`): the embedding half is hoisted into one helper both callers use, never
   duplicated; a failed embedding is one `Warn` and the import continues.
4. The importer's outcome is one `Info` line on success and one `Error` with `MEMORY_IMPORT_INVALID` on failure; no
   message text is logged at any level.
5. `app/tests/cli_test.cpp` pins the flag's parsing and its refusal, and `app/tests/test_memory_writer.cpp` keeps the
   hoisted helper's behaviour; a fake importer pins the summary and the no-channel-start-on-failure path in
   `app/tests/app_test.cpp`.
6. [RUNTIME](../docs/RUNTIME.md) and [MEMORY](../docs/MEMORY.md) describe the command and the `import_cursor`
   resume, and the phase's lasting decisions move there when the plan is removed.
7. `make test PRESET=gcc-15-debug` passes; `make asan && make tsan` passes (the run path is a coroutine).
8. `make local-gate PRESET=clang-22-libcxx-debug` → `GATE PASSED`.
9. One commit: `feat(app): --import-history imports before the bot starts`.
10. The same commit closes the phase: delete `todo/mvp_history_import.md` and move its row in
    [ROADMAP](../docs/ROADMAP.md) from Planned to Delivered with the one-line summary.

## Files

1. `app/src/cli.{hpp,cpp}`, `app/src/app.cpp`, `app/include/app/runtime.hpp`, `app/src/runtime.cpp`.
2. `app/src/wiring/graph.{hpp,cpp}` and `app/src/wiring/memory_writer.{hpp,cpp}` (the shared embed-and-save helper).
3. `app/tests/cli_test.cpp`, `app/tests/app_test.cpp`, `app/tests/test_memory_writer.cpp`.
4. `docs/RUNTIME.md`, `docs/MEMORY.md`, `docs/ROADMAP.md`, `todo/mvp_history_import.md` (deleted).

## Dependencies

- After 078.

## Out of scope

- Rerunning an interrupted import automatically: a rerun is the same command, and the cursor makes it a no-op for
  what already landed.
- Any change to the channel or to Brain: the import ends before the session starts.
