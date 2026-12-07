# 026 — Four files at the 500-line ceiling, split along their responsibility

**Status: decided, not implemented.**

## Why

`docs/CODING_CONVENTIONS.md § Testing` — **One file, one responsibility, at most 500 lines** — counts blank
lines and comments, and four `.cpp` files sit at or within 30 lines of it: `qr/src/qr_code.cpp` (**500**),
`channel_tg/src/tg_channel_auth.cpp` (489), `core/tests/config_test.cpp` (479),
`channel_tg/tests/test_lifecycle.cpp` (472). The rule says a file that would cross the ceiling is *split along
its responsibility, not compressed to fit*. Each of these has a natural seam already visible in its layout — a
namespace of tables, a cluster of helpers, a group of cases — so the split is a move, not a redesign.

Two of the four are where task 015 will land a `@file` block: `qr_code.cpp` is exactly at 500 and goes to 502
the day that task arrives (015 records the ceiling in its own criterion 10). Doing 026 first makes 015's
block fit everywhere.

## Acceptance Criteria

1. **`lib/shared/qr/src/qr_code.cpp` (500)** — the file's own section markers name the seams; the heaviest is
   `/* ----- the grid ----- */` at L117 through L288 (170 lines: the module grid, the function patterns,
   the zigzag data placement) and `/* ----- mask scoring` at L289–373 (85 lines). The grid moves to
   `src/qr_grid.cpp` with a `qr_grid.hpp` declaring what the encoder calls (the types the grid builds and the
   placement entry point); the mask-scoring penalties move with it (they read the grid). `qr_code.cpp` keeps the
   tables, Reed–Solomon, the bit buffer and the whole-encode orchestration (~245 lines); `qr_grid.cpp` is ~255.
   Each file opens with its `/** @file */` role line (015's format, landed here for these files only).
2. **`lib/domains/channel_tg/src/tg_channel_auth.cpp` (489)** — the anonymous namespace at its top, L28–111
   (84 lines: Telegram's answers to a mistyped credential, the flood-wait classification, the
   `tg://login?token=` match and the helpers that follow) moves to `src/auth_helpers.hpp/.cpp` — pure
   functions over `td_api` objects, no `TgChannel` state. `tg_channel_auth.cpp` keeps the dispatcher and the
   authorization states from `TgChannel::setup_proxy()` (L113) on. Both under 420.
3. **`lib/core/tests/config_test.cpp` (479)** — the per-field validation cases move to
   `config_validation_test.cpp`: every `TEST_CASE` from "an unknown key is rejected by name" (L165) through "a
   malformed proxy link is rejected by name" (L395–419) — 13 cases, ~255 lines. `config_test.cpp` keeps parsing,
   the documented defaults and the example-as-template cases (L34–164) plus the file-level errors at the end
   (L420–479: `tdlib_db_key` decode and rejection, the placeholder, the missing file). This mirrors the
   existing `config_llm_test.cpp` split (the file's own comment at L32 names that precedent). Both under 300.
4. **`lib/domains/channel_tg/tests/test_lifecycle.cpp` (472)** — the receive-boundary cases (from the
   `/* The receive loop is its own exception boundary` comment, L142, to the end) move to
   `test_receive_boundary.cpp`, sharing `channel_fixture.hpp` as the other files do. Both under 350.
5. Each new `.cpp` is added to its target's source list in the module's `CMakeLists.txt`; no test case is
   renamed, deleted or loosened — the `ctest -N` count is **234 before and after**, and `rules-check` stays
   green (every `RULE-*` pin still names an existing case). `make test PRESET=clang-22-libcxx-debug`,
   `PRESET=gcc-15-debug` and `make local-gate PRESET=clang-22-libcxx-debug` → `GATE PASSED`.
6. `find app lib -name '*.cpp' | xargs wc -l | awk '$1 > 460'` prints only the four new files' *old* names if
   any remain — the commit body records the post-split line count of all eight files.

## Files

1. `lib/shared/qr/{src,include}` — `qr_grid.{hpp,cpp}` new, `qr_code.cpp` trimmed; `CMakeLists.txt`.
2. `lib/domains/channel_tg/src` — `auth_helpers.{hpp,cpp}` new, `tg_channel_auth.cpp` trimmed; `CMakeLists.txt`.
3. `lib/core/tests` — `config_validation_test.cpp` new, `config_test.cpp` trimmed; `CMakeLists.txt`.
4. `lib/domains/channel_tg/tests` — `test_receive_boundary.cpp` new, `test_lifecycle.cpp` trimmed; `CMakeLists.txt`.
5. One commit: `refactor: four files at the 500-line ceiling split along their responsibility`, deleting this
   task file.

## Out of scope

Any behaviour change (a move is a move — the diff of each split must show deletions and identical insertions
only); headers (no ceiling); the 015 `@file` blocks for the rest of the tree.
