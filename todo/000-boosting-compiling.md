# 000 — The per-task build/test/lint loop takes about an hour; make it seconds

- **Priority:** Critical. Do this before any other task; every other task pays this cost.
- **Category:** Build / Developer experience / Agent workflow

## Affected files

- `CMakeLists.txt`, `cmake/aw_smlq_sfw__add_domain.cmake`, `app/CMakeLists.txt`, `CMakePresets.json`
- `Makefile`
- `AGENTS.md`, `README.md`, `docs/ARCHITECTURE.md`

Must not change: `.clang-tidy`, `.clang-format`, any `*.cpp` / `*.hpp`, any `DEPS` / `PRIVATE_DEPS` list, `conan/`, `.github/`.

## Problem

Measured on the agent container (16 cores; repository and Conan cache on a 9p Windows bind mount).

| Step | Today | Cause |
|---|---|---|
| Link `smlq_sfw`, `smlq_sfw_app_tests`, `channel_tg_tests` | 250–280 s each | GNU ld 2.44 is the default linker. The same link with lld takes 0.7 s. |
| Compile one TU | 4–9 s plus 3–5 s of `clang-scan-deps` | CMake scans every C++23 TU for modules (`.ddi` / `.modmap` steps); the project has no modules. |
| `ctest`, 99 tests | 43 s | Serial, one process per test case. |
| `make lint` | several minutes | Rebuilds, then runs clang-tidy serially over all 31 TUs every time (1–49 s each). |
| `make build`, `make test`, `make lint` | 3–5 s extra each | Every one re-runs `cmake --preset`. |

One edit to `tg_channel.cpp` costs about 5 minutes of linking before a single test runs.

Measured in a scratch tree with the changes below: clean build 20 s, rebuild after `tg_channel.cpp` 12 s, all tests 10 s, lint 1 s when nothing changed and 60–70 s worst case.

## Risk

About 100 tasks at an hour each. The slow loop also pushes agents to skip or narrow verification.

## Changes

### 1. `CMakeLists.txt`: no module scan, lld for Debug links

Insert after the `CMAKE_CXX_EXTENSIONS` line, before any `add_subdirectory`:

```cmake
# No first-party C++ modules: without this CMake runs a dependency scan on every TU and doubles compile time.
set(CMAKE_CXX_SCAN_FOR_MODULES OFF)

# GNU ld needs minutes per TDLib-linked binary, lld under a second. Debug only: release artifacts keep their linker.
# GCC finds ld.lld only through -B.
find_program(SMLQ_SFW_LLD ld.lld HINTS /usr/lib/llvm-22/bin)
if(SMLQ_SFW_LLD AND NOT MSVC)
    cmake_path(GET SMLQ_SFW_LLD PARENT_PATH SMLQ_SFW_LLD_DIR)
    add_link_options("$<$<CONFIG:Debug>:-fuse-ld=lld>" "$<$<CONFIG:Debug>:-B${SMLQ_SFW_LLD_DIR}>")
elseif(NOT MSVC)
    message(WARNING "ld.lld not found: Debug links fall back to the default linker (minutes per TDLib binary)")
endif()

# Ninja does not know clang-tidy reads .clang-tidy. Putting its hash on the command line re-lints every TU when it changes.
if(CMAKE_CXX_CLANG_TIDY)
    set_property(DIRECTORY APPEND PROPERTY CMAKE_CONFIGURE_DEPENDS "${CMAKE_CURRENT_SOURCE_DIR}/.clang-tidy")
    file(SHA256 "${CMAKE_CURRENT_SOURCE_DIR}/.clang-tidy" SMLQ_SFW_TIDY_HASH)
    add_compile_definitions(SMLQ_SFW_CLANG_TIDY_CONFIG=${SMLQ_SFW_TIDY_HASH})
endif()
```

### 2. Tests: parallel across binaries, serial within one

Test cases of one binary share fixed temp directories, so plain `ctest -j` fails. Lock per binary instead; no test source changes.

- `cmake/aw_smlq_sfw__add_domain.cmake`:
  `catch_discover_tests(${DOMAIN_NAME}_tests PROPERTIES RESOURCE_LOCK ${DOMAIN_NAME}_tests LABELS ${DOMAIN_NAME})`
- `app/CMakeLists.txt`:
  `catch_discover_tests(${PROJECT_NAME}_app_tests PROPERTIES RESOURCE_LOCK ${PROJECT_NAME}_app_tests LABELS app)`

### 3. `CMakePresets.json`: lint preset

Add a configure preset and a matching build preset:

```json
{
    "name": "clang-22-libcxx-lint",
    "displayName": "Clang 22 (libc++) Debug, clang-tidy on every TU",
    "inherits": "clang-22-libcxx-debug",
    "cacheVariables": { "CMAKE_CXX_CLANG_TIDY": "clang-tidy-22;--warnings-as-errors=*" }
}
```

```json
{ "name": "clang-22-libcxx-lint", "configurePreset": "clang-22-libcxx-lint" }
```

The Makefile already derives the Conan profile `clang-22-libcxx` and build type `Debug` from this name, as it does for `gcc-15-asan`.

### 4. `Makefile`

Variables: change `LINT_PRESET`, delete `CLANG_TIDY_WARNINGS_AS_ERRORS` (the flag now lives in the preset), add two.

```make
LINT_PRESET  ?= clang-22-libcxx-lint
# EXCLUDE_FROM_ALL targets must be listed here or their sources are never linted; the lint recipe checks it.
LINT_TARGETS ?= all smlq_sfw_tdlib_leak_probe
# Empty means serial. Test cases of one binary never overlap (RESOURCE_LOCK); binaries run side by side.
CTEST_JOBS   ?= --parallel
```

Configure once instead of on every build (same pattern as `.deps.stamp`):

```make
CONFIGURE_STAMP := build/$(PRESET)/.configure.stamp

# Afterwards the generated build system re-runs CMake by itself when a CMakeLists.txt changes.
$(CONFIGURE_STAMP): $(DEPS_STAMP) CMakePresets.json
	rm -f CMakeUserPresets.json
	cmake --preset $(PRESET)
	@touch $@

configure: $(CONFIGURE_STAMP)

build: $(CONFIGURE_STAMP)
	cmake --build --preset $(PRESET) --config $(BUILD_TYPE) --parallel
	cmake --install build/$(PRESET) --config $(BUILD_TYPE) --prefix dist/$(PRESET)

ctest-only:
	ctest --preset $(PRESET) -C $(BUILD_TYPE) --output-on-failure --no-tests=error $(CTEST_JOBS) $(CTEST_ARGS)
```

Inner loop and commit gate:

```make
QUICK_TARGET = $(if $(filter app,$(DOMAIN)),smlq_sfw_app_tests,$(DOMAIN)_tests)

# Inner loop: one domain's test binary. Never a substitute for `make gate`.
quick: $(CONFIGURE_STAMP)
	@test -n "$(DOMAIN)" || { echo "usage: make quick DOMAIN=<core|telemetry|net|channel_tg|storage|llm|brain|app> [CTEST_ARGS='-R <regex>']"; exit 2; }
	cmake --build --preset $(PRESET) --config $(BUILD_TYPE) --parallel --target $(QUICK_TARGET)
	ctest --preset $(PRESET) -C $(BUILD_TYPE) --output-on-failure --no-tests=error $(CTEST_JOBS) -L '^$(DOMAIN)$$' $(CTEST_ARGS)

# Commit gate: everything AGENTS.md requires, fail-fast.
gate:
	"$(MAKE)" format
	"$(MAKE)" test
	"$(MAKE)" lint
	@echo "GATE PASSED ($(PRESET))"
```

Lint: keep the tool-presence block as it is, then replace the last three lines of the recipe with:

```make
	if [ -n "$(CPP_FILES)" ]; then $(CLANG_FORMAT) --dry-run --Werror $(CPP_FILES); fi; \
	"$(MAKE)" configure PRESET=$(LINT_PRESET); \
	db=build/$(LINT_PRESET)/compile_commands.json; \
	for f in $(CPP_SOURCE_FILES); do \
		grep -qF "$(CURDIR)/$$f\"" $$db || { echo "ERROR: $$f is in no CMake target, clang-tidy cannot see it"; exit 1; }; \
	done; \
	cmake --build --preset $(LINT_PRESET) --parallel --target $(LINT_TARGETS) -- -k 0; \
	for o in $$(grep -o '"output": "[^"]*"' $$db | cut -d'"' -f4); do \
		[ -f "$$o" ] || { echo "ERROR: $$o was not built, add its target to LINT_TARGETS"; exit 1; }; \
	done
```

- clang-tidy now runs as part of each compile in the lint tree, so Ninja re-lints exactly the TUs a change reaches.
- `-k 0` reports every violation in one pass.
- The two loops prove the lint tree covers every `.cpp` the old `find`-based recipe covered.

Also:

- `coverage`: call `"$(MAKE)" ctest-only PRESET=$(COVERAGE_PRESET) CTEST_JOBS=` so `.gcda` files are written serially.
- `.PHONY`: add `configure quick gate`.
- `help`: add `quick` and `gate`; fix the `lint` line.

### 5. `AGENTS.md`

Replace the Commands block:

```sh
make quick DOMAIN=brain PRESET=clang-22-libcxx-debug   # inner loop: build and run one domain's tests
make gate  PRESET=clang-22-libcxx-debug                # commit gate: format, build, all tests, lint
make format | build | test | lint                      # the gate's steps, one by one
make asan && make tsan                                 # sanitizer trees (gcc-15)
```

Replace the "Always test locally" bullet under Testing with:

> **Always test locally** before claiming it works: `make gate PRESET=clang-22-libcxx-debug` must end with `GATE PASSED`. CI is a gate, not a debugger.

Add a section before "Testing":

```markdown
## Task loop

Backlog tasks are `todo/NNN-*.md`. One task = one commit; never batch tasks and never commit half a task.

1. Start from a clean tree (`git status --short` prints nothing). The task's Acceptance Criteria are the definition of done.
2. Iterate with `make quick DOMAIN=<domain> PRESET=clang-22-libcxx-debug`; add `CTEST_ARGS='-R "<regex>"'` for one case.
3. Before committing, run `make gate PRESET=clang-22-libcxx-debug`. The gate always covers the whole repository: Ninja rebuilds, relinks and re-lints exactly what the diff reaches. Never narrow it by hand, never replace it with `make quick`, never skip it for a docs-only change (an unchanged tree passes in about 20 s).
4. Run the extra checks the diff calls for, in addition to the gate:

   | The diff… | Also run |
   |---|---|
   | touches threads, mutexes, coroutines, shutdown or lifetime order, or the task names a sanitizer | `make asan && make tsan` |
   | touches `CMakeLists.txt`, `cmake/`, `CMakePresets.json`, `conan/`, `Makefile` or compiler-specific code | `make test PRESET=gcc-15-debug` |
   | the task names coverage | `make coverage` |

5. Fix a failure at its cause. Do not silence it (new `NOLINT`, relaxed `.clang-tidy`, deleted or loosened test, raised timeout) unless the task itself asks for that. If a criterion cannot be met, stop and report.
6. Commit once: the change, its tests, the doc updates and the deletion of the task file, with a Conventional Commit message.
7. Before any push: `make test PRESET=gcc-15-debug && make asan && make tsan`.

A gate that runs longer than five minutes is a defect, not something to wait out: check for the `ld.lld not found` CMake warning and for `.ddi` steps in the build output.
```

### 6. `README.md`, `docs/ARCHITECTURE.md`

- README Quick Start note: configuration is cached in `build/<preset>/.configure.stamp`; `make lint` builds its own tree `build/clang-22-libcxx-lint`; mention `make quick` and `make gate`.
- ARCHITECTURE "Build and Test": same commands as the `AGENTS.md` block.

## Acceptance Criteria

Record a baseline before editing: `ctest --preset clang-22-libcxx-debug -N | tail -1`, and the pass/fail lists of `make asan` and `make tsan`.

- [ ] `grep -c '\.ddi' build/clang-22-libcxx-debug/build.ninja` prints 0.
- [ ] `readelf -p .comment build/clang-22-libcxx-debug/app/smlq_sfw` and the same for `build/gcc-15-asan/app/smlq_sfw` show `Linker: … LLD`. A `*-release` tree's `build.ninja` contains no `-fuse-ld=lld`.
- [ ] After `touch lib/channel_tg/src/tg_channel.cpp`, `make build PRESET=clang-22-libcxx-debug` finishes in under 30 s. A second run with no change takes under 5 s and prints no `Configuring done`.
- [ ] `make test PRESET=clang-22-libcxx-debug` runs the baseline number of tests, all pass, three runs in a row; the ctest phase takes under 30 s.
- [ ] `make quick DOMAIN=brain PRESET=clang-22-libcxx-debug` builds only `brain_tests` and runs only brain tests. `DOMAIN=nope` fails; a missing `DOMAIN` prints the usage and fails.
- [ ] `make lint` passes from an empty `build/clang-22-libcxx-lint`; a second run takes under 5 s.
- [ ] The lint tree's `compile_commands.json` has exactly as many entries as `find app lib -name '*.cpp' | wc -l` (31 today).
- [ ] Negative lint test: append `int smlq_lint_probe(int* p) { return p == 0 ? 1 : 2; }` to `lib/net/src/stub.cpp`. `make lint` fails twice in a row with `modernize-use-nullptr`; after `git checkout lib/net/src/stub.cpp` it passes.
- [ ] Appending a comment line to `.clang-tidy` makes `make lint` re-lint all TUs (Ninja step count of at least 31); revert it afterwards.
- [ ] `make asan` and `make tsan` give the same pass/fail lists as the baseline, twice each. If parallel runs flake under TSan, pass `CTEST_JOBS=` in the `tsan` recipe and say so in the commit message.
- [ ] `make coverage` still produces `coverage.xml` at or above the 42 % CI threshold.
- [ ] `make gate PRESET=clang-22-libcxx-debug` prints `GATE PASSED`. On an unchanged tree it takes under 60 s.
- [ ] `git diff --stat` lists only the files under "Affected files" plus the deleted task file. `.clang-tidy`, sources and tests are byte-identical.
- [ ] `AGENTS.md`, `README.md` and `docs/ARCHITECTURE.md` describe `quick`, `gate` and the lint tree.

## Out of scope

- Default `PRESET` and the `rm -f CMakeUserPresets.json` line (task 040).
- Splitting `lib/channel_tg/tests/test_tg_channel.cpp`. Its clang-tidy run, about 50 s of static analysis, is the remaining floor of a lint pass that touches it.
- Moving `build/` and the Conan cache off the 9p mount (container configuration; roughly another 2× on compile).
- ccache, mold, PCH, shared libraries, split DWARF, Pimpl, feature flags, modules: not needed once the link takes under a second and a clean build 20 s.
