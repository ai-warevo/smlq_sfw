# Formatting, lint, the sanitizers and coverage: the common quality targets, run by CI and locally. Reads PYTHON and
# BUILD_TYPE from the root Makefile. CPP_FILES and LINT_SOURCE_FILES stay recursive (`=`): the file lists are taken
# when lint runs, not when the makefiles are read.

# ── Format and lint inputs ──
CLANG_FORMAT ?= clang-format-22
CLANG_TIDY   ?= clang-tidy-22
CLANGXX      ?= clang++-22
LINT_PRESET  ?= clang-22-libcxx-lint
# The one way to run `make local-gate` on a host without the clang-22 tools (Windows). Without it a missing tool fails
# the lint; a skip that reads as success is how an unlinted change reaches CI.
LINT_SKIP    ?=
# EXCLUDE_FROM_ALL targets must be listed here or their sources are never linted; the lint recipe checks it.
LINT_TARGETS ?= all smlq_sfw_tdlib_leak_probe
# Empty means serial. Test cases of one binary never overlap (RESOURCE_LOCK); binaries run side by side.
CTEST_JOBS   ?= --parallel

# ── Sanitizers and coverage inputs ──
ASAN_PRESET     ?= gcc-15-asan
TSAN_PRESET     ?= gcc-15-tsan
TSAN_SETARCH    ?= setarch $$(uname -m) -R
COVERAGE_PRESET ?= gcc-15-coverage
COVERAGE_XML    ?= coverage.xml
COVERAGE_HTML   ?= htmlcov
GCOV            ?= gcov-15
GCOVR_FILTERS   ?= app/ lib/
GCOVR_EXCLUDES  ?= lib/.*/tests/ app/tests/ app/main.cpp
GCOVR_OPTS      ?= --gcov-ignore-errors=no_working_dir_found --gcov-ignore-parse-errors=negative_hits.warn_once_per_file \
                   --exclude-unreachable-branches --exclude-throw-branches --print-summary

# ── File discovery ──
CPP_DIRS         := app lib
CPP_EXTS         := cpp cxx c hpp hxx h
CPP_FIND_ARGS    := $(patsubst %,-o -name '*.%',$(CPP_EXTS))
CPP_FILES        = $(shell find $(CPP_DIRS) -type f \( -false $(CPP_FIND_ARGS) \) 2>/dev/null)
CPP_SOURCE_FILES = $(shell find $(CPP_DIRS) -type f \( -name '*.cpp' -o -name '*.cxx' -o -name '*.c' \) 2>/dev/null)
# The other OS's platform sources are in no CMake target on this host, so clang-tidy cannot see them; scripts/lint.py
# syntax-checks the ones that need no OS headers.
OTHER_OS_SRC     := $(if $(filter Windows_NT,$(OS)),posix,win32)
OTHER_OS_TWIN_SOURCES := $(wildcard lib/shared/platform/src/$(OTHER_OS_SRC)/*.cpp)
LINT_SOURCE_FILES = $(shell find $(CPP_DIRS) -type f \( -name '*.cpp' -o -name '*.cxx' -o -name '*.c' \) \
                         -not -path '*/src/$(OTHER_OS_SRC)/*' -not -name '$(OTHER_OS_SRC)_test.cpp' 2>/dev/null)
# The @file guard's inputs: the same set as Doxyfile's source patterns, so the check and the generator agree.
DOCS_SOURCES      = $(shell find $(CPP_DIRS) -type f \( -name '*.hpp' -o -name '*.cpp' \) 2>/dev/null)

.PHONY: format docs lint asan tsan coverage

# make format
format:
	@if [ -n "$(CPP_FILES)" ]; then $(CLANG_FORMAT) -i $(CPP_FILES); fi

# One invocation on purpose: LINT_SKIP=1 with a missing tool must end the whole target, not one step of it.
# MAKE_COMMAND, not MAKE: GNU make executes a recipe line that contains $(MAKE) even under `make -n`.
# The scripts' own tests run first, unconditionally: the gate covers nothing else under scripts/, so a broken helper
# (deps, lock, coverage, smoke) can otherwise sit under a green gate.
# make lint
# make lint LINT_SKIP=1
lint:
	@$(PYTHON) -m unittest discover -s scripts/tests
	@$(PYTHON) scripts/lint.py --make="$(MAKE_COMMAND)" --preset=$(LINT_PRESET) --targets $(LINT_TARGETS) \
		--clang-format=$(CLANG_FORMAT) --clang-tidy=$(CLANG_TIDY) --clangxx=$(CLANGXX) \
		$(if $(filter 1,$(LINT_SKIP)),--skip-if-missing) \
		--format-files $(CPP_FILES) --sources $(LINT_SOURCE_FILES) --twins $(OTHER_OS_TWIN_SOURCES)

# Doxygen cannot report a file without a block while EXTRACT_ALL is set, so the guard is here: a source file the
# docs would list without a brief fails the target instead of the reviewer noticing the silent gap.
# make docs
docs:
	@command -v doxygen >/dev/null 2>&1 || { echo "ERROR: doxygen not found on PATH -- install it, see docs/DEVELOPMENT.md" >&2; exit 1; }
	@missing=$$(grep -L '@file' $(DOCS_SOURCES)); if [ -n "$$missing" ]; then echo "ERROR: no @file block in:" >&2; echo "$$missing" >&2; exit 1; fi
	@cmake -E make_directory build/doxygen
	doxygen Doxyfile
	@echo "Doxygen HTML: build/doxygen/html/index.html"

# The sanitizer presets are gcc-15 (DEVELOPMENT, Toolchains); CTEST_ARGS passes through to the sub-make.
# make asan
# make asan CTEST_ARGS='-R brain'
asan:
	"$(MAKE)" test PRESET=$(ASAN_PRESET)

# make tsan
tsan:
	"$(MAKE)" build PRESET=$(TSAN_PRESET)
	@if command -v setarch >/dev/null 2>&1; then \
		$(TSAN_SETARCH) "$(MAKE)" ctest-only PRESET=$(TSAN_PRESET); \
	else \
		"$(MAKE)" ctest-only PRESET=$(TSAN_PRESET); \
	fi

# make coverage
coverage:
	$(PYTHON) scripts/coverage.py --make="$(MAKE_COMMAND)" --preset=$(COVERAGE_PRESET) --gcov=$(GCOV) \
		--filters $(GCOVR_FILTERS) --excludes $(GCOVR_EXCLUDES) --xml=$(COVERAGE_XML) --html=$(COVERAGE_HTML) \
		$(if $(GCOVR_OPTS),-- $(GCOVR_OPTS))
