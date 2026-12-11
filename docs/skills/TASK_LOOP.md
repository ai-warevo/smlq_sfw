# Task loop

The step-by-step SOP from a backlog task to a push. The commands themselves are in
[BUILD_AND_TEST](BUILD_AND_TEST.md); the human contribution rules are in [CONTRIBUTING](../CONTRIBUTING.md).

Backlog tasks are `todo/NNN-*.md`. One task = one commit; never batch tasks and never commit half a task.

1. Start from a clean tree (`git status --short` prints nothing). The task's Acceptance Criteria are the definition of done. A task that changes what the bot does, says or exposes also names the `docs/e2e/<domain>.md` scenario it updates, the way a rule task names its `RULE-*` ID — the catalog in [E2E_SCENARIOS](../E2E_SCENARIOS.md) is the spec a future `make e2e` test is generated from, so it moves with the code, never after it.
2. Iterate with `make local-quick DOMAIN=<domain> PRESET=<preset>` (`clang-22-libcxx-debug` on Linux, `msvc-debug` on Windows); add `CTEST_ARGS='-R "<regex>"'` for one case.
3. Before committing, run `make local-gate PRESET=<preset>`. The gate always covers the whole repository: Ninja rebuilds, relinks and re-lints exactly what the diff reaches, and `lines-check` fails it when a C++ file under `app/` or `lib/` is over 500 lines (headers included), `rules-check` when `docs/DOMAIN_RULES.md` is stale or cites a test case that no longer exists, `debt-check` when `docs/DEBT.md` is not what the `ponytail:` markers generate, `docs-check` when a human page names or links an agent document, an agent page is not linked from `AGENTS.md`, `AGENTS.md` is over its 130-line router ceiling, a `docs/e2e/*.md` scenario page is not linked from `docs/E2E_SCENARIOS.md`, is over its 200-line ceiling or breaks the case grammar (no tag class, no setup, no action, no machine-checkable assertion surface), a `local-*`/`prod-*`/`ci-*` target is named in no page, or a relative link or its `#anchor` does not resolve. Never narrow it by hand, never replace it with `make local-quick`, never skip it for a docs-only change (an unchanged tree passes in about 20 s). On Windows the gate cannot lint (see [BUILD_AND_TEST](BUILD_AND_TEST.md)): run `make local-gate PRESET=clang-22-libcxx-debug` on Linux before pushing, so the change is linted before CI does it.
4. Run the extra checks the diff calls for, in addition to the gate:

   | The diff… | Also run |
   |---|---|
   | touches threads, mutexes, coroutines, shutdown or lifetime order, or the task names a sanitizer | `make asan && make tsan` (Linux only) |
   | touches `CMakeLists.txt`, `cmake/`, `CMakePresets.json`, `conan/`, `Makefile`, `mk/` or compiler-specific code | `make test PRESET=gcc-15-debug`, and on Windows `make test PRESET=msvc-debug` on the other OS too |
   | touches `scripts/` | every target that calls the script changed (`make ci-lock-check`, `make smoke`, `make coverage`, `make deps`) and its unit tests under `scripts/tests/` (`make lint` runs them, so the gate covers them) |
   | touches a parser a fuzz target drives, anything under `tests/fuzz/`, or a header one of them includes | `make fuzz` (Linux only; [Fuzzing § Before a commit](../FUZZING.md#before-a-commit)) |
   | the task names coverage | `make coverage` (Linux only) |

5. Fix a failure at its cause. Do not silence it (new `NOLINT`, relaxed `.clang-tidy`, deleted or loosened test, raised timeout) unless the task itself asks for that. If a criterion cannot be met, stop and report.
6. Commit once: the change, its tests, the doc updates — including the `docs/e2e/<domain>.md` case the behaviour change adds, updates or deletes, with its `Assert` lines stating what the bot now does — and the deletion of the task file, with a Conventional Commit message.
7. Before any push: `make test PRESET=gcc-15-debug && make asan && make tsan` on Linux, and `make test` on Windows when the diff touches compiler-specific code or the build.

`make tsan` failing with `failed to set personality` or `unable to disable ASLR` means the container blocks TSan: stop and report, it is not a pass. A gate that runs longer than five minutes is a defect, not something to wait out: check for the `ld.lld not found` CMake warning and for `.ddi` steps in the build output.
