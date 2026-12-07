# 015 — Doxygen `@file` blocks replace the hand-kept directory tree

**Status: decided, not implemented.** The two open choices were taken by the owner (§ Decisions); the change lands
when this task is picked up, in the order the § Files list gives.

## Why

`docs/ARCHITECTURE.md § Directory Structure` is a 140-line ASCII tree with a one-line role per file, written and
kept by hand. It is already wrong: 23 of the 135 `.hpp`/`.cpp` files under `app/` and `lib/` are absent from it
(`itelemetry.hpp`, `metrics.hpp`, `config.cpp`, `error.cpp`, `response_validator.hpp`, `test_prompt_thread.cpp`,
the three metrics tests, `win32_test.cpp`, …), and every `foo.hpp/.cpp` pair hides its `.cpp` behind the brace
shorthand. A doc that lists files will always lose to the editor that adds one.

The role of a file belongs in the file, next to the code it describes, written by the person who changes it in the
same commit. Doxygen turns those blocks into the same tree the section drew by hand, plus a source browser, and —
the part the manual tree never had — a warning when a file has no block. The prose sections of `ARCHITECTURE.md`
(Event Flow, Domain Boundaries, Constructor Injection, …) stay: they explain rules and flow, which a per-file
comment cannot. Nothing in the tree is symbol-level documentation; that rule (`/** */` only where a public API
needs external documentation) is unchanged.

## Decisions

1. **Local-only build.** `make docs` renders into `build/doxygen/`; no CI job, no GitHub Pages. The Doxyfile sets
   `WARN_AS_ERROR = FAIL_ON_WARNINGS`, so a later CI job is one workflow step. Publishing is a separate task.
2. **Every file gets a block, tests included.** The manual tree documented tests too; dropping them would lose
   facts such as "every case tagged with its `RULE-*` IDs".

## Acceptance Criteria

1. `Doxyfile` at the root: `INPUT = app lib docs/ARCHITECTURE.md docs/ROADMAP.md docs/CODING_CONVENTIONS.md
   docs/DOMAIN_RULES.md`, `FILE_PATTERNS = *.cpp *.hpp`, `RECURSIVE = YES`, `EXTRACT_ALL = YES`,
   `WARN_IF_UNDOCUMENTED = YES`, `WARN_NO_PARAMDOC = YES`, `WARN_AS_ERROR = FAIL_ON_WARNINGS`, `QUIET = YES`,
   `OUTPUT_DIRECTORY = build/doxygen`, `GENERATE_LATEX = NO`, `HAVE_DOT = NO`, `SOURCE_BROWSER = YES`,
   `STRIP_FROM_PATH` = the repo root, `JAVADOC_AUTOBRIEF = YES`, `USE_MDFILE_AS_MAINPAGE = docs/ARCHITECTURE.md`.
   No `@dir` blocks anywhere: the layer rule is `AGENTS.md`'s table, enforced by `aw_smlq_sfw__check_domain_graph()`.
2. `make docs` exists in `mk/quality.mk`, takes no `PRESET`, fails with `doxygen not found` when the tool is
   missing (the `command -v` check, the same explicit failure a missing `clang-tidy` gives), and ends with the path
   of `build/doxygen/html/index.html`. It is listed in `make help` and is **not** part of `local-gate`.
3. Every `.hpp` and `.cpp` under `app/` and `lib/` — 135 files, the 16 `platform/src/{posix,win32}` twins
   included — opens with a `/** @file <basename> … */` block above the include guard (above the first include in a
   `.cpp`): one or two sentences of what the file decides and why, the first sentence the brief. A test file's block
   names the production behaviour its cases assert. The wording of the existing 94 tree lines is carried over, not
   rewritten; the 23 undocumented files get a block written from reading the file. The 34 existing leading
   `/* … */` role comments (`app.cpp`, `http_worker.hpp`, …) become the `@file` block with their text kept; a
   guard note ("Private to …; hand-written guard because llvm-header-guard …") stays a separate `/* */` block.
   `for f in $(find app lib -name '*.hpp' -o -name '*.cpp'); do grep -q "@file $(basename "$f")" "$f" || echo
   "MISSING $f"; done` prints nothing.
4. `make docs` runs with **zero warnings** (the Doxyfile makes any warning a failure) and produces
   `build/doxygen/html/index.html`; the Files page lists 135 files, each with a brief.
5. `docs/ARCHITECTURE.md § Directory Structure` keeps its heading and anchor; its body becomes one paragraph: the
   layers are the table in `AGENTS.md`, the folder under `lib/` *is* the layer and `check_domain_graph` enforces
   it, the per-file tree is `make docs` → `build/doxygen/html/` where each file's `@file` block is its entry. No
   other section changes.
6. `AGENTS.md:57` points at `make docs` instead of "The full tree is in …"; `AGENTS.md § Comments` and
   `docs/CODING_CONVENTIONS.md § Comments` carry the **File role** rule — every `.hpp`/`.cpp` under `app/` and
   `lib/` opens with a `/** @file */` block stating its one responsibility, maintained in the same commit as the
   file because `make docs` warns on a file that has none; a public class or function still gets its own `/** */`
   only when it needs external documentation (the existing Doxygen line, unchanged).
7. `docs/DEVELOPMENT.md`: `doxygen` joins the Linux host tool list and the Dockerfile sentence; `make docs` joins
   the § Build loop list with one sentence (output under `build/doxygen/`, the `docs/*.md` links to `../todo/`
   and `../AGENTS.md` are dead in the generated HTML — local-only, accepted). `README.md § Documentation` gains an
   *API reference* line: generated by `make docs`.
8. `docker/Dockerfile` installs `doxygen` (DEVELOPMENT § Toolchains: the image carries every tool the Makefile
   names). `on_push__main_docker` rebuilds on the `docker/` path — the intended effect, no workflow change.
9. `make format` changes nothing beyond the inserted blocks (`ReflowComments: false`); `make local-gate
   PRESET=clang-22-libcxx-debug` ends with `GATE PASSED`.
10. The one-off insertion script is not committed: it has no caller after this task (`scripts/` is for Makefile
    targets). The 500-line ceiling counts comments: `qr_code.cpp` is at 500 today and goes to 502 — its block is
    two lines and carries `ponytail: 2 lines over the ceiling — split the masking tables out when next touched`.

## Files

In order:

1. `Doxyfile` (new) — criterion 1.
2. `mk/quality.mk`, root `Makefile` (help) — criterion 2.
3. `docker/Dockerfile` — criterion 8.
4. `app/**`, `lib/**` — the 135 blocks (criterion 3): the 94 tree lines migrated, the 23 gaps written, the 34
   leading comments converted. `make format` after.
5. `docs/ARCHITECTURE.md` — criterion 5.
6. `AGENTS.md`, `docs/CODING_CONVENTIONS.md` — criterion 6.
7. `docs/DEVELOPMENT.md`, `README.md` — criterion 7.
8. Checks (criterion 9), then one commit: `docs(architecture): replace the hand-kept directory tree with per-file
   Doxygen @file blocks` — and the deletion of this task file.

## Out of scope

Symbol-level Doxygen (`@param`/`@return` across the public API); `HAVE_DOT` call and caller graphs (Graphviz in
the Dockerfile plus one Doxyfile key when wanted); publishing to GitHub Pages; a CI job that fails on an
undocumented file.
