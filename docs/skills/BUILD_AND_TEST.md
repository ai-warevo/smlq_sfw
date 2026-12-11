# Build and test commands

Pass `PRESET=<preset>` explicitly on every command. The Makefile's default follows the host — `msvc-debug` on
Windows, `clang-22-libcxx-debug` elsewhere — so a bare `make build` resolves to a preset that exists on the
machine that runs it; the explicit form is still what the examples use, because a shell's history outlives the
machine. The full build loop and what each command needs:
[DEVELOPMENT § Build loop](../DEVELOPMENT.md#build-loop); from source, on the host:
[LOCAL § From source, on the host](../LOCAL.md#from-source-on-the-host).

```sh
make local-quick DOMAIN=brain PRESET=clang-22-libcxx-debug   # inner loop: build and run one domain's tests
make local-gate  PRESET=clang-22-libcxx-debug                # commit gate: format, lines-check, build, all tests, lint, rules-check, debt-check, docs-check
make format | build | test | lint                      # the gate's steps, one by one
make local-run PRESET=<preset>                               # deps → build → install to dist/<preset>/ → start that binary
make smoke                                             # start the installed binary with --version (no credentials)
make asan && make tsan                                 # sanitizer trees (gcc-15; Linux only)
make fuzz                                              # bounded libFuzzer smoke (Linux; see TASK_LOOP)
```

Lint runs on the Linux clang-22 toolchain only; on Windows `LINT_SKIP=1` (`make local-gate PRESET=msvc-debug
LINT_SKIP=1`) is the explicit opt-out, and the change is linted for the first time in CI — format it first or run
the gate on Linux before pushing. `make asan`, `make tsan` and `make coverage` are `gcc-15-*` presets and do not
exist on Windows. The toolchain matrix and what each preset covers:
[DEVELOPMENT § Toolchains](../DEVELOPMENT.md#toolchains).
