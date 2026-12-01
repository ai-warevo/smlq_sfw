VERSION := $(shell cat VERSION)
PRESET  ?= gcc-15-debug

# ── Toolchains & Conan ──
CONAN_PROFILE := $(subst .,-,$(basename $(subst -,.,$(PRESET))))
BUILD_TYPE    := $(if $(filter %-release,$(PRESET)),Release,Debug)

# ── Format & Lint ──
CLANG_FORMAT ?= clang-format-22
CLANG_TIDY   ?= clang-tidy-22
LINT_PRESET  ?= clang-22-libcxx-debug
CLANG_TIDY_WARNINGS_AS_ERRORS ?= --warnings-as-errors='*'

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
GCOVR_OPTS      ?= --gcov-ignore-errors=no_working_dir_found --exclude-unreachable-branches --exclude-throw-branches --print-summary

GCOVR_FILTER_ARGS  := $(foreach f,$(GCOVR_FILTERS),--filter '$(CURDIR)/$(f)')
GCOVR_EXCLUDE_ARGS := $(foreach e,$(GCOVR_EXCLUDES),--exclude '$(CURDIR)/$(e)')

# ── File discovery (deferred evaluation) ──
CPP_DIRS         := app lib
CPP_EXTS         := cpp cxx c hpp hxx h
CPP_FIND_ARGS    := $(patsubst %,-o -name '*.%',$(CPP_EXTS))
CPP_FILES        = $(shell find $(CPP_DIRS) -type f \( -false $(CPP_FIND_ARGS) \) 2>/dev/null)
CPP_SOURCE_FILES = $(shell find $(CPP_DIRS) -type f \( -name '*.cpp' -o -name '*.cxx' -o -name '*.c' \) 2>/dev/null)

.PHONY: help deps format lint build test asan tsan coverage clean

help:
	@echo "smlq_sfw Makefile (v$(VERSION), default PRESET=$(PRESET))"
	@echo ""
	@echo "Targets:"
	@echo "  make help      Show this help message"
	@echo "  make deps      Install Conan dependencies for PRESET"
	@echo "  make format    Format all C/C++ files with clang-format"
	@echo "  make lint      Run clang-format check and clang-tidy ($(LINT_PRESET))"
	@echo "  make build     Configure, build, and install into dist/<preset>"
	@echo "  make test      Run ctest suite (uses PRESET)"
	@echo "  make asan      Build and run tests with ASan + UBSan ($(ASAN_PRESET))"
	@echo "  make tsan      Build and run tests with TSan ($(TSAN_PRESET))"
	@echo "  make coverage  Build, test, and generate coverage report ($(COVERAGE_PRESET))"
	@echo "  make clean     Remove build/, dist/, and coverage artifacts"

deps:
	# --lockfile ensures reproducible transitive dependency graph
	# Update with: conan lock create conan/conanfile.txt --profile:host=conan/profiles/<profile> --profile:build=conan/profiles/<profile> --lockfile-out=conan/conan.lock
	conan install conan/conanfile.txt --lockfile=conan/conan.lock -pr:a=conan/profiles/$(CONAN_PROFILE) -s build_type=$(BUILD_TYPE) --output-folder=build/$(PRESET) --build=missing

format:
	@if [ -n "$(CPP_FILES)" ]; then $(CLANG_FORMAT) -i $(CPP_FILES); fi

lint:
	@if ! command -v $(CLANG_FORMAT) >/dev/null 2>&1 || ! command -v $(CLANG_TIDY) >/dev/null 2>&1; then \
		if [ "$$CI" = "true" ]; then \
			echo "ERROR: $(CLANG_FORMAT) or $(CLANG_TIDY) not found in CI"; \
			exit 1; \
		fi; \
		echo "SKIP: lint tools not found"; \
		exit 0; \
	fi; \
	"$(MAKE)" build PRESET=$(LINT_PRESET); \
	if [ -n "$(CPP_FILES)" ]; then $(CLANG_FORMAT) --dry-run --Werror $(CPP_FILES); fi; \
	if [ -n "$(CPP_SOURCE_FILES)" ]; then $(CLANG_TIDY) -p build/$(LINT_PRESET) $(CLANG_TIDY_WARNINGS_AS_ERRORS) $(CPP_SOURCE_FILES); fi

build: deps
	cmake --preset $(PRESET)
	cmake --build --preset $(PRESET) --config $(BUILD_TYPE) --parallel
	cmake --install build/$(PRESET) --config $(BUILD_TYPE) --prefix dist/$(PRESET)

test: build
	ctest --preset $(PRESET) -C $(BUILD_TYPE) --output-on-failure

asan:
	"$(MAKE)" build PRESET=$(ASAN_PRESET)
	"$(MAKE)" test  PRESET=$(ASAN_PRESET)

tsan:
	"$(MAKE)" build PRESET=$(TSAN_PRESET)
	@if command -v setarch >/dev/null 2>&1; then \
		$(TSAN_SETARCH) "$(MAKE)" test PRESET=$(TSAN_PRESET); \
	else \
		"$(MAKE)" test PRESET=$(TSAN_PRESET); \
	fi

coverage:
	@command -v gcovr >/dev/null 2>&1 || { echo "ERROR: gcovr not found"; exit 1; }
	@command -v $(GCOV) >/dev/null 2>&1 || { echo "ERROR: $(GCOV) not found"; exit 1; }
	"$(MAKE)" build PRESET=$(COVERAGE_PRESET)
	find build/$(COVERAGE_PRESET) -name '*.gcda' -delete
	"$(MAKE)" test  PRESET=$(COVERAGE_PRESET)
	cmake -E rm -rf $(COVERAGE_HTML) $(COVERAGE_XML)
	cmake -E make_directory $(COVERAGE_HTML)
	gcovr -r . build/$(COVERAGE_PRESET) --gcov-executable $(GCOV) $(GCOVR_FILTER_ARGS) $(GCOVR_EXCLUDE_ARGS) $(GCOVR_OPTS) --xml $(COVERAGE_XML) --html-details $(COVERAGE_HTML)/index.html
	@echo "✓ Coverage report: $(COVERAGE_HTML)/index.html"

clean:
	cmake -E rm -rf build dist $(COVERAGE_HTML) $(COVERAGE_XML)
