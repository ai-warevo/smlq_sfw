# 096d — e2e: the process harness, the test binary and WireMock

**Status: planned.**

## Why

The 39 `drive=process` cases need the real bootstrap, runtime, logger, metrics and SQLite, but no Telegram account.
The production binary hardcodes the TDLib channel and the catalog names no offline inbound seam.

## Acceptance Criteria

1. `app::run(std::span<char*>, ChannelFactory)` is added; the existing `app::run(argv)` delegates to it with
   `channel_tg::create_channel`, so production behavior and the app tests are unchanged.
2. `app/tests/e2e/app_main.cpp` builds `smlq_sfw_e2e_app`, a `BUILD_TESTING`/`EXCLUDE_FROM_ALL` target that is never
   installed; it runs the real bootstrap with the test channel factory.
3. `ScriptedTdClient` (process variant) reads `SMLQ_E2E_SCENARIO` (auth, chats/users/contacts, self id, timed text
   messages, `send_error`, receive failures), answers `getMe`/`getContacts`, and appends every request as JSONL to
   `SMLQ_E2E_TRACE`.
4. `scripts/e2e/` gains `Sandbox` (temp dir, config merge, process start/stop, bounded polling, metrics/health/DB/log/
   trace assertions), the WireMock lifecycle (pinned `wiremock/wiremock:3.13.2`, mappings mounted read-only, removed
   in `finally`), and `observability.py` with `E2E-OBS-01`; `make e2e --only E2E-OBS-01` passes.
5. `docs/E2E_SCENARIOS.md` § The drive surfaces names the test-mode binary for cases that need inbound and the
   installed binary for command/exit-code cases; the `make e2e` contract stays true.
6. `mk/e2e.mk` builds the test binary; Docker absent → exit 2 with `--graph-only` guidance.
7. `make test PRESET=gcc-15-debug`, `make asan`, `make tsan`, `make local-gate PRESET=clang-22-libcxx-debug` pass;
   one commit: `feat(e2e): add the process harness and the test channel`, deleting this task file.

## Files

1. `app/include/app/app.hpp`, `app/src/app.cpp`.
2. `app/tests/e2e/app_main.cpp`, `scripted_td_client.{hpp,cpp}`, `app/CMakeLists.txt`.
3. `scripts/e2e/__init__.py`, `support.py`, `registry.py`, `process/observability.py`, `scripts/e2e.py`,
   `scripts/tests/test_e2e.py`.
4. `docs/E2E_SCENARIOS.md`, `mk/e2e.mk`.

## Dependencies

- After 096c.

## Out of scope

- The domain process cases — 096j, 096k, 096l, 096m.
- Windows signal handling; the process drive is POSIX-first (documented).
