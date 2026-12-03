# 045 — `.clang-tidy` is inherited from another project and disables relevant checks

- **Priority:** Low
- **Category:** Static analysis

## Affected files & line numbers

- `.clang-tidy:33` — `-cert-*` ("too strict for a library"); `docs/mvp_infra.md:115` says to keep `cert-*`.
- `.clang-tidy:98` — `-concurrency-mt-unsafe` ("startup code, not multi-threaded") in a multi-threaded application.
- `.clang-tidy:26,28,81,90` — `-bugprone-exception-escape`, `-bugprone-unchecked-optional-access`, `-bugprone-empty-catch`, `-cppcoreguidelines-init-variables`.
- `.clang-tidy:40-41,77,79-104,105-109` — rationales about `thread_local` pool context, `when_all`, binary serialization, `dlsym`, "tobus-specific" and "tpl-specific" exclusions.
- `.clang-tidy:125` — `HeaderFilterRegex: '.*/smlq_sfw/(app|lib|include|src)/'` depends on the checkout directory name.
- Stale suppressions for checks that are globally off: `app/src/app.cpp:25,45,46,107`; `app/src/env.cpp:8,13`; `lib/brain/src/orchestrator.cpp:68`; `lib/channel_tg/src/tg_channel.cpp:477` (two of three names); `lib/core/include/core/channel/ichannel.hpp:17`.
- `Makefile:39,100` — clang-tidy receives only `.cpp` files; `lib/llm/include/llm/*.hpp` and `lib/storage/include/storage/sqlite_memory_store.hpp` are included by no translation unit and are never compiled or analysed.

## Problem

The check list was written for the `tobus`/`tpl` libraries. Checks that match this application's actual defect classes (command execution, `getenv`/`system` in threaded code, swallowed exceptions) are disabled with reasons that do not apply here, while the source carries `NOLINT` markers for them — so the markers neither suppress anything nor document a reviewed exception. Header diagnostics vanish when the repository is cloned under another directory name.

## Risk

Static analysis reports "clean" for code it was configured not to look at.

## Acceptance Criteria

- [ ] Each disabled check has a reason valid for this repository or is re-enabled; `cert-*`, `concurrency-mt-unsafe`, `bugprone-empty-catch`, and `bugprone-exception-escape` are re-evaluated first.
- [ ] Comments about other projects are removed.
- [ ] `HeaderFilterRegex` does not depend on the checkout directory name.
- [ ] Every `NOLINT` in `app/` and `lib/` names an enabled check and states a reason; stale ones are removed.
- [ ] Every public header is compiled by at least one translation unit that `make lint` analyses.
