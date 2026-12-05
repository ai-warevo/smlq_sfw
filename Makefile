VERSION := $(shell cat VERSION)
PRESET  ?= msvc-debug

# ── Toolchains & Conan ──
CONAN_PROFILE := $(subst .,-,$(basename $(subst -,.,$(PRESET))))
CONAN_PROFILE_PATH := conan/profiles/$(CONAN_PROFILE)
BUILD_TYPE    := $(if $(filter %-release,$(PRESET)),Release,Debug)
CONAN_DEPS_BUILD ?= missing # or never
CONAN_FILE       ?= conan/conanfile.py
CONAN_LOCK       ?= conan/conan.lock
EXT_RECIPES   := $(patsubst %/,%,$(dir $(wildcard conan/recipes/*/conanfile.py)))

# ── Format & Lint ──
CLANG_FORMAT ?= clang-format-22
CLANG_TIDY   ?= clang-tidy-22
CLANGXX      ?= clang++-22
LINT_PRESET  ?= clang-22-libcxx-lint
# The one way to run `make gate` on a host without the clang-22 tools (Windows): LINT_SKIP=1. Without it a missing
# tool fails the lint; a skip that reads as success is how an unlinted change reaches CI.
LINT_SKIP    ?=
# EXCLUDE_FROM_ALL targets must be listed here or their sources are never linted; the lint recipe checks it.
LINT_TARGETS ?= all smlq_sfw_tdlib_leak_probe
# Empty means serial. Test cases of one binary never overlap (RESOURCE_LOCK); binaries run side by side.
CTEST_JOBS   ?= --parallel

# ── Sanitizers & Coverage ──
ASAN_PRESET     ?= gcc-15-asan
TSAN_PRESET     ?= gcc-15-tsan
TSAN_SETARCH    ?= setarch $$(uname -m) -R
COVERAGE_PRESET ?= gcc-15-coverage
COVERAGE_XML    ?= coverage.xml
COVERAGE_HTML   ?= htmlcov
GCOV            ?= gcov-15
GCOVR_FILTERS   ?= app/ lib/
GCOVR_EXCLUDES  ?= lib/.*/tests/ app/tests/ app/main.cpp
# gcov-15 reports a negative hit count on the unreachable return after an exhaustive switch (GCC PR 68080): the
# case counts it sums exceed the function's entry count, and the remainder lands on the line after the switch.
# gcovr treats that as a parse error and produces no report at all, so the one known bug is a warning, not fatal.
GCOVR_OPTS      ?= --gcov-ignore-errors=no_working_dir_found --gcov-ignore-parse-errors=negative_hits.warn_once_per_file \
                   --exclude-unreachable-branches --exclude-throw-branches --print-summary

GCOVR_FILTER_ARGS  := $(foreach f,$(GCOVR_FILTERS),--filter '$(CURDIR)/$(f)')
GCOVR_EXCLUDE_ARGS := $(foreach e,$(GCOVR_EXCLUDES),--exclude '$(CURDIR)/$(e)')

# ── File discovery (deferred evaluation) ──
CPP_DIRS         := app lib
CPP_EXTS         := cpp cxx c hpp hxx h
CPP_FIND_ARGS    := $(patsubst %,-o -name '*.%',$(CPP_EXTS))
CPP_FILES        = $(shell find $(CPP_DIRS) -type f \( -false $(CPP_FIND_ARGS) \) 2>/dev/null)
CPP_SOURCE_FILES = $(shell find $(CPP_DIRS) -type f \( -name '*.cpp' -o -name '*.cxx' -o -name '*.c' \) 2>/dev/null)
# The other OS's halves of lib/shared/platform are in no CMake target on this host, so clang-tidy cannot see them.
# lint still syntax-checks the ones that include only standard headers: that catches the incomplete-type pimpl
# destructor and plain typos in the twins CI never builds (two shipped that way). A twin including its own OS's
# headers (windows.h, termios.h, …) cannot be checked here and is skipped; the Windows CI job compiles those.
# So is a twin that calls the MSVC CRT's secure API (getenv_s, _putenv_s, _wsopen_s, …): those names exist only
# in the UCRT, so a check against glibc headers would fail on the declaration, not on the code.
OTHER_OS_SRC     := $(if $(filter Windows_NT,$(OS)),posix,win32)
OTHER_OS_TWIN_SOURCES := $(wildcard lib/shared/platform/src/$(OTHER_OS_SRC)/*.cpp)
# The MSVC CRT's own headers (<io.h>, <share.h>) exist only on Windows, like <windows.h>.
OS_HEADER_PATTERN := '<(windows|winsock2|ws2tcpip|conio|termios|unistd|signal|sys/)[^>]*>|<io\.h>|<share\.h>'
MSVC_CRT_PATTERN := '\b(getenv_s|_putenv_s|_wputenv_s|_wsopen_s|_sopen_s|_wopen_s)\b'
LINT_SOURCE_FILES = $(shell find $(CPP_DIRS) -type f \( -name '*.cpp' -o -name '*.cxx' -o -name '*.c' \) \
                        -not -path '*/src/$(OTHER_OS_SRC)/*' -not -name '$(OTHER_OS_SRC)_test.cpp' 2>/dev/null)
# The installed executable of the current preset (relative to the repository root; `./` so a shell never
# consults PATH).
SMLQ_BIN         := $(if $(filter Windows_NT,$(OS)),,./)dist/$(PRESET)/bin/smlq_sfw$(if $(filter Windows_NT,$(OS)),.exe)

.PHONY: help deps ext-deps format lint configure build test asan tsan coverage clean install update-deps create-deps ctest-only quick gate smoke run lock lock-check

help:
	@echo "smlq_sfw Makefile (v$(VERSION), default PRESET=$(PRESET))"
	@echo ""
	@echo "Targets:"
	@echo "  make help      Show this help message"
	@echo "  make deps      Install cached Conan dependencies for PRESET"
	@echo "  make ext-deps  Build local external Conan recipes for PRESET"
	@echo "  make format    Format all C/C++ files with clang-format"
	@echo "  make quick     Build and run one domain's tests: DOMAIN=<core|platform|qr|telemetry|channel_tg|brain|app>"
	@echo "  make gate      Commit gate: format, test, lint ($(PRESET) + $(LINT_PRESET))"
	@echo "  make lint      clang-format check, then clang-tidy through the lint tree ($(LINT_PRESET)); LINT_SKIP=1 when the tools are missing"
	@echo "  make build     Configure, build, and install into dist/<preset>"
	@echo "  make test      Run ctest suite (uses PRESET)"
	@echo "  make smoke     Start the installed dist/<preset>/bin/smlq_sfw with --version and --help (no credentials)"
	@echo "  make asan      Build and run tests with ASan + UBSan ($(ASAN_PRESET))"
	@echo "  make tsan      Build and run tests with TSan ($(TSAN_PRESET))"
	@echo "  make coverage  Build, test, and generate coverage report ($(COVERAGE_PRESET))"
	@echo "  make lock      Regenerate conan/conan.lock from conanfile.py for PRESET (run make deps first); commit the result"
	@echo "  make lock-check  Fail when conan/conan.lock is out of date with conanfile.py (CI's lint job runs it)"
	@echo "  make clean     Remove build/, dist/, and coverage artifacts"

create-deps:
	conan create ../tpl -pr:a=$(CONAN_PROFILE_PATH) -s build_type=$(BUILD_TYPE) --build=missing
	conan create ../tobus -pr:a=$(CONAN_PROFILE_PATH) -s build_type=$(BUILD_TYPE) --build=missing

ext-deps:
	@if [ -z "$(EXT_RECIPES)" ]; then echo "No local Conan recipes found"; exit 0; fi
	@set -e; for recipe in $(EXT_RECIPES); do \
		conan create $$recipe -pr:a=$(CONAN_PROFILE_PATH) -s build_type=$(BUILD_TYPE) --build=missing; \
	done

# The sibling libraries float on their default branch by owner decision (docs/ARCHITECTURE.md § Build and Test),
# so the one record of what a build linked is this line: `conan create` packages whatever is checked out, and a
# release is rebuilt from the commit it names. --dirty marks a tree with uncommitted changes, which is not a
# rebuildable source.
install:
	@if [ ! -d "../tpl" ]; then git clone https://github.com/ai-warevo/tpl.git ../tpl; fi
	@if [ ! -d "../tobus" ]; then git clone https://github.com/ai-warevo/tobus.git ../tobus; fi
	@echo "siblings: tpl=$$(git -C ../tpl describe --always --dirty) tobus=$$(git -C ../tobus describe --always --dirty)"
	"$(MAKE)" create-deps

DEPS_STAMP := build/$(PRESET)/.deps.stamp

deps: $(DEPS_STAMP)

# Stamp keeps build/test from re-running conan create/install; re-run `make deps` (or touch inputs) to refresh.
$(DEPS_STAMP): $(CONAN_FILE) $(CONAN_LOCK) $(CONAN_PROFILE_PATH)
	@"$(MAKE)" install
	@mkdir -p build/$(PRESET)
	@conan install $(CONAN_FILE) --lockfile=$(CONAN_LOCK) --lockfile-partial -pr:a=$(CONAN_PROFILE_PATH) -s build_type=$(BUILD_TYPE) --output-folder=build/$(PRESET) --build=$(CONAN_DEPS_BUILD) || \
	(echo ""; echo "Package installation failed for PRESET=$(PRESET). If the remote has no matching binary, use --build=missing or build the dependency recipe explicitly."; exit 1)
	@touch $(DEPS_STAMP)

update-deps:
	rm -f $(DEPS_STAMP)
	rm -f build/*/.deps.stamp
	cd ../tpl && git pull
	cd ../tobus && git pull
	conan remove "aw_tpl/*" -c
	conan remove "aw_tobus/*" -c
	"$(MAKE)" deps

# ── Lockfile ──
# conan.lock pins every ConanCenter recipe of the closure, the transitive ones included (openssl and zlib arrive
# through prometheus-cpp). The first-party recipes stay out on purpose: aw_tpl/aw_tobus are packaged from a
# sibling checkout whose VERSION many commits share, and tdlib is pinned by the commit and sha256 in its own
# recipe. A locked first-party recipe would not be reproducible, only harder to update: a new sibling commit
# under the same VERSION makes `conan install` fail on a package id the lock no longer matches, and a VERSION
# bump would be overridden by the stale lock. Hence --lockfile-partial in `deps`, and hence `lock-check`: the
# partial lock controls version ranges, and `conan install` refuses an exact version that conflicts with a
# locked transitive entry (fmt, which spdlog also requires), but a direct-only recipe whose exact version in
# conanfile.py moved, or a newly added requirement, passes silently. So the two files are compared by recipe
# name/version. Package ids and timestamps are per configuration and are not compared. Both targets SKIP on
# Windows: the tdlib recipe adds openssl, zlib and gperf there, so the closure differs by OS and the committed
# lock is the Linux one.
# ponytail: Linux-only lock; when a Windows lock is wanted, key conan.lock per OS and lock on both.
FIRST_PARTY_REQUIRES := aw_tpl/* aw_tobus/* tdlib/*
LOCK_NAMES := python3 conan/lock_names.py

# Regenerates the closure of $(CONAN_FILE) into $(1) without the first-party recipes. --lockfile="" stops Conan
# from seeding the result with the committed conan/conan.lock it finds next to the conanfile: without it a
# recipe dropped from conanfile.py would survive every regeneration. The graph must be resolvable — the aw_*
# packages in the cache and tdlib built, which `make deps` does on a development box and the CI image bakes in
# (its lint job runs this without a `make deps`) — and Conan's own error names the recipe that is missing.
define REGENERATE_LOCK
	conan lock create $(CONAN_FILE) --lockfile="" --lockfile-out=$(1) -pr:a=$(CONAN_PROFILE_PATH) -s build_type=$(BUILD_TYPE) && \
	for req in $(FIRST_PARTY_REQUIRES); do \
		conan lock remove --lockfile=$(1) --lockfile-out=$(1) --requires=$$req >/dev/null || exit 1; \
	done
endef

lock: $(DEPS_STAMP)
	@if [ "$(OS)" = "Windows_NT" ]; then echo "SKIP: the committed lock is the Linux closure (tdlib adds openssl/zlib/gperf on Windows)"; exit 0; fi
	@mkdir -p build/$(PRESET)
	$(call REGENERATE_LOCK,build/$(PRESET)/conan.lock.fresh)
	cp build/$(PRESET)/conan.lock.fresh $(CONAN_LOCK)
	@echo "wrote $(CONAN_LOCK) ($(PRESET), $(BUILD_TYPE)); commit it"

# No prerequisite on purpose: $(DEPS_STAMP) lists conanfile.py as a prerequisite, so hanging off it would rebuild
# the stamp first and let `conan install`, not this check, report (or pass) the drift. lock-check reads a
# conanfile.py that has drifted from the lock; it only needs the graph to resolve.
lock-check:
	@if [ "$(OS)" = "Windows_NT" ]; then echo "SKIP: the committed lock is the Linux closure"; exit 0; fi
	@mkdir -p build/$(PRESET)
	@$(call REGENERATE_LOCK,build/$(PRESET)/conan.lock.fresh) || \
	{ echo "ERROR: the dependency graph of $(CONAN_FILE) does not resolve (see above). On a development box run"; \
	  echo "       'make deps PRESET=$(PRESET)' first; a version conflicting with a locked transitive entry is another"; \
	  echo "       cause — then 'make lock PRESET=$(PRESET)' and commit the result"; exit 1; }
	@$(LOCK_NAMES) $(CONAN_LOCK) > build/$(PRESET)/conan.lock.committed.names
	@$(LOCK_NAMES) build/$(PRESET)/conan.lock.fresh > build/$(PRESET)/conan.lock.fresh.names
	@diff build/$(PRESET)/conan.lock.committed.names build/$(PRESET)/conan.lock.fresh.names || \
	{ echo "ERROR: $(CONAN_LOCK) is out of date with $(CONAN_FILE) (recipe name/version above: < committed, > fresh)"; \
	  echo "       run 'make lock PRESET=$(PRESET)' and commit the result"; exit 1; }
	@echo "LOCK OK ($(PRESET))"

format:
	@if [ -n "$(CPP_FILES)" ]; then $(CLANG_FORMAT) -i $(CPP_FILES); fi

lint:
	@set -e; \
	missing=$$(for t in $(CLANG_FORMAT) $(CLANG_TIDY); do command -v $$t >/dev/null 2>&1 || printf '%s ' "$$t"; done); \
	if [ -n "$$missing" ]; then \
		if [ "$(LINT_SKIP)" = "1" ]; then echo "SKIP: lint tools not found: $$missing(LINT_SKIP=1)"; exit 0; fi; \
		echo "ERROR: lint tools not found: $$missing-- install them, or pass LINT_SKIP=1 to skip lint explicitly."; \
		exit 1; \
	fi; \
	if [ -n "$(CPP_FILES)" ]; then $(CLANG_FORMAT) --dry-run --Werror $(CPP_FILES); fi; \
	"$(MAKE)" configure PRESET=$(LINT_PRESET); \
	db=build/$(LINT_PRESET)/compile_commands.json; \
	for f in $(LINT_SOURCE_FILES); do \
		grep -qF "$(CURDIR)/$$f\"" $$db || { echo "ERROR: $$f is in no CMake target, clang-tidy cannot see it"; exit 1; }; \
	done; \
	for f in $(OTHER_OS_TWIN_SOURCES); do \
		{ grep -qE $(OS_HEADER_PATTERN) $$f || grep -qE $(MSVC_CRT_PATTERN) $$f; } && continue; \
		$(CLANGXX) -std=c++23 -stdlib=libc++ -fsyntax-only -I lib/shared/platform/include $$f || { echo "ERROR: $$f (the other OS's half, in no target here) does not compile"; exit 1; }; \
	done; \
	cmake --build --preset $(LINT_PRESET) --parallel --target $(LINT_TARGETS) -- -k 0; \
	for o in $$(grep -o '"output": "[^"]*"' $$db | cut -d'"' -f4); do \
		[ -f "$$o" ] || { echo "ERROR: $$o was not built, add its target to LINT_TARGETS"; exit 1; }; \
	done

# Stamp keeps build/test/lint from re-running cmake. Ninja re-runs CMake by itself when a CMakeLists.txt changes,
# but `lint` reads compile_commands.json before it builds, so the stamp also depends on the CMake sources: a new
# translation unit is then visible to the "in a CMake target" check the first time.
CONFIGURE_STAMP := build/$(PRESET)/.configure.stamp
# Every CMakeLists.txt at any depth: lib/<layer>/<module>/CMakeLists.txt is three levels down since the layer
# move, and a two-level wildcard silently missed all of them — a source added to a domain's list then never
# reconfigured a preset, and clang-tidy read a stale compile_commands.json.
CMAKE_SOURCES   := CMakeLists.txt $(shell find lib app -name CMakeLists.txt 2>/dev/null)

$(CONFIGURE_STAMP): $(DEPS_STAMP) CMakePresets.json $(CMAKE_SOURCES)
	rm -f CMakeUserPresets.json
	cmake --preset $(PRESET)
	@touch $@

configure: $(CONFIGURE_STAMP)

build: $(CONFIGURE_STAMP)
	cmake --build --preset $(PRESET) --config $(BUILD_TYPE) --parallel
	cmake --install build/$(PRESET) --config $(BUILD_TYPE) --prefix dist/$(PRESET)

test: build
	@"$(MAKE)" ctest-only

ctest-only:
	ctest --preset $(PRESET) -C $(BUILD_TYPE) --output-on-failure --no-tests=error $(CTEST_JOBS) $(CTEST_ARGS)

QUICK_TARGET = $(if $(filter app,$(DOMAIN)),smlq_sfw_app_tests,$(DOMAIN)_tests)

# Inner loop: one domain's test binary. Never a substitute for `make gate`.
quick: $(CONFIGURE_STAMP)
	@test -n "$(DOMAIN)" || { echo "usage: make quick DOMAIN=<core|platform|qr|telemetry|channel_tg|brain|app> [CTEST_ARGS='-R <regex>']"; exit 2; }
	cmake --build --preset $(PRESET) --config $(BUILD_TYPE) --parallel --target $(QUICK_TARGET)
	ctest --preset $(PRESET) -C $(BUILD_TYPE) --output-on-failure --no-tests=error $(CTEST_JOBS) -L '^$(DOMAIN)$$' $(CTEST_ARGS)

# Commit gate: everything AGENTS.md requires, fail-fast.
gate:
	"$(MAKE)" format
	"$(MAKE)" test
	"$(MAKE)" lint
	@echo "GATE PASSED ($(PRESET))"

asan:
	"$(MAKE)" test PRESET=$(ASAN_PRESET)

tsan:
	"$(MAKE)" build PRESET=$(TSAN_PRESET)
	@if command -v setarch >/dev/null 2>&1; then \
		$(TSAN_SETARCH) "$(MAKE)" ctest-only PRESET=$(TSAN_PRESET); \
	else \
		"$(MAKE)" ctest-only PRESET=$(TSAN_PRESET); \
	fi

coverage:
	@command -v gcovr >/dev/null 2>&1 || { echo "ERROR: gcovr not found"; exit 1; }
	@command -v $(GCOV) >/dev/null 2>&1 || { echo "ERROR: $(GCOV) not found"; exit 1; }
	"$(MAKE)" build PRESET=$(COVERAGE_PRESET)
	find build/$(COVERAGE_PRESET) -name '*.gcda' -delete
	"$(MAKE)" ctest-only PRESET=$(COVERAGE_PRESET) CTEST_JOBS=
	cmake -E rm -rf $(COVERAGE_HTML) $(COVERAGE_XML)
	cmake -E make_directory $(COVERAGE_HTML)
	gcovr -r . build/$(COVERAGE_PRESET) --gcov-executable $(GCOV) $(GCOVR_FILTER_ARGS) $(GCOVR_EXCLUDE_ARGS) $(GCOVR_OPTS) --xml $(COVERAGE_XML) --html-details $(COVERAGE_HTML)/index.html
	@echo "✓ Coverage report: $(COVERAGE_HTML)/index.html"

clean:
	cmake -E rm -rf build dist $(COVERAGE_HTML) $(COVERAGE_XML)

run: build
	$(SMLQ_BIN)

# Startup smoke check for CI: the installed binary must answer --version with ./VERSION and document --config,
# with no config.json, no credentials and no logger. The recipe shell is dash, which has no reliable pipefail,
# and `binary | grep` would report grep's status — so the binary's own exit status is captured first; a binary
# that prints the right line and then crashes, or that the loader cannot start, fails here with its message.
# ponytail: POSIX-only recipe (grep -F, -q); on Windows it runs under the CI job's Git Bash, which has grep.
smoke: build
	@out=$$($(SMLQ_BIN) --version) && printf '%s\n' "$$out" | grep -Fx "smlq_sfw $(VERSION)"
	@out=$$($(SMLQ_BIN) --help) && printf '%s\n' "$$out" | grep -q -- "--config"
	@echo "SMOKE PASSED ($(SMLQ_BIN))"
