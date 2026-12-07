# The developer's loop: the inner test cycle, the commit gate, the lock and dependency refreshes, cleaning, running
# and smoke-testing the installed binary. Reads PYTHON, DEPS_STAMP, CONFIGURE_STAMP, SMLQ_BIN and VERSION from the
# root Makefile; LOCK_ARGS comes from ci.mk.

.PHONY: local-update-deps local-lock local-quick local-gate local-clean local-run smoke

# make local-update-deps PRESET=clang-22-libcxx-debug
local-update-deps:
	rm -f $(DEPS_STAMP)
	rm -f build/*/.deps.stamp
	cd ../tpl && git pull
	cd ../tobus && git pull
	conan remove "aw_tpl/*" -c
	conan remove "aw_tobus/*" -c
	"$(MAKE)" deps

# The explicit lock refresh; how it and ci-lock-check seed Conan differently is written next to LOCK_ARGS in ci.mk.
# make local-lock PRESET=gcc-15-debug
local-lock: $(DEPS_STAMP)
	$(PYTHON) scripts/lock.py create $(LOCK_ARGS)

QUICK_TARGET = $(if $(filter app,$(DOMAIN)),smlq_sfw_app_tests,$(DOMAIN)_tests)
# make local-quick DOMAIN=brain PRESET=clang-22-libcxx-debug
# make local-quick DOMAIN=core CTEST_ARGS='-R trace'
local-quick: $(CONFIGURE_STAMP)
	@test -n "$(DOMAIN)" || { echo "usage: make local-quick DOMAIN=<domain> [CTEST_ARGS='-R <regex>']"; exit 2; }
	cmake --build --preset $(PRESET) --config $(BUILD_TYPE) --parallel --target $(QUICK_TARGET)
	ctest --preset $(PRESET) -C $(BUILD_TYPE) --output-on-failure --no-tests=error $(CTEST_JOBS) -L '^$(DOMAIN)$$' $(CTEST_ARGS)

# Commit gate: everything AGENTS.md requires, fail-fast. Never narrowed by hand.
# make local-gate PRESET=clang-22-libcxx-debug
# make local-gate PRESET=msvc-debug LINT_SKIP=1
local-gate:
	"$(MAKE)" format
	"$(MAKE)" test
	"$(MAKE)" lint
	"$(MAKE)" rules-check
	@echo "GATE PASSED ($(PRESET))"

# make local-clean
local-clean:
	cmake -E rm -rf build dist $(COVERAGE_HTML) $(COVERAGE_XML)

# make local-run PRESET=gcc-15-debug
local-run: build
	$(SMLQ_BIN)

# make smoke PRESET=clang-22-libcxx-debug
smoke: build
	@$(PYTHON) scripts/smoke.py $(SMLQ_BIN) $(VERSION)
