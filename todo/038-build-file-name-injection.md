# 038 — build: the gate never evaluates a file name

**Status: decided, not implemented.**

## Why

`CPP_FILES`, `LINT_SOURCE_FILES`, `DOCS_SOURCES` and `EXT_RECIPES` come from `find`/`wildcard` and are spliced unquoted into shell recipes (`clang-format -i $(CPP_FILES)`, `grep -L … $(DOCS_SOURCES)`, `scripts/lint.py --format-files $(CPP_FILES)`, `deps.py create … $(EXT_RECIPES)`). A file whose name contains a shell metacharacter — possible in a contributor's branch — is executed as code by `make format`, `make lint`, `make docs` or `make ext-deps` on a reviewer's machine. `local-clean`'s `rm -rf $(COVERAGE_HTML)` deletes whatever that unquoted variable names.

## Acceptance Criteria

1. `make format` feeds the file list NUL-safely (`find … -print0 | xargs -0 $(CLANG_FORMAT) -i`), `make docs`'s missing-`@file` check uses the same pipeline, and `scripts/lint.py` reads its source and format lists from NUL-separated list files (`--sources-from`, `--format-files-from`) written by `find -print0`; `scripts/tests/test_lint.py` covers a name with a space and a `;` and asserts no extra argv word is produced.
2. `COMPOSE_SERVICE`, `COVERAGE_HTML`, `COVERAGE_XML` and `GCOVR_OPTS` are quoted where they are expanded; `local-clean`'s `rm -rf` gets `--` and refuses an empty `COVERAGE_HTML`/`COVERAGE_XML`; `DOMAIN` is validated against the registered domain list (an empty or unknown value fails the recipe before `ctest`); `CTEST_ARGS`'s deliberate word-splitting is documented at its definition.
3. The gate still passes on the unchanged tree (`make local-gate PRESET=clang-22-libcxx-debug` → `GATE PASSED`) and `make local-quick DOMAIN=brain PRESET=clang-22-libcxx-debug` works with the new transport.
4. One commit: `fix(build): the gate never evaluates a file name`, deleting this task file.

## Files

1. `mk/quality.mk`, `mk/build.mk`, `mk/local.mk`, `mk/prod.mk`.
2. `scripts/lint.py`, `scripts/tests/test_lint.py`.
3. `docs/DEVELOPMENT.md` only if the transport is documented there.

## Out of scope

Operator-typed Make variables generally (they are the operator's own shell); a `make` rewrite.
