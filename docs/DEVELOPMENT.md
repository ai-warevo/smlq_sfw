# Development

## Toolchains and presets

Every `make` command takes `PRESET=<preset>`. Use `clang-22-libcxx-debug` on Linux for the linting toolchain, `gcc-15-debug` for the GCC build, and `msvc-debug` or `msvc-release` on Windows. The default follows the host, but explicit presets are safer in saved commands.

The presets are in `CMakePresets.json`. Conan generates each preset's toolchain under `build/<preset>/` and does not write a root `CMakeUserPresets.json`.

A Linux host needs CMake 4.3 or newer, clang 22, libc++/libc++abi 22, clang-format-22, clang-tidy-22, lld-22, GCC 15 and gcovr for GCC sanitizer/coverage presets, and `gperf` for TDLib's configure. `docker/Dockerfile` provides the development image and builds TDLib for both toolchains. Both it and `docker/Dockerfile.prod` (the release image) pin `ubuntu:26.04` by index digest; the bump command is in each Dockerfile. CI runs in `ghcr.io/ai-warevo/smlq_sfw/ci-cpp23:<variant>`, rebuilt by `on_push__main_docker` from the organisation's image — a pull request, `main` and a release all pass the same `docker_image_prefix`, because the reusable's default image carries neither the lint tools nor the first-party Conan packages. Third-party actions are pinned by commit SHA with the release they name in a comment; the reusable workflows and the CI image tags float on `main` by owner decision ([ARCHITECTURE § Build and Test](ARCHITECTURE.md#build-and-test)).

## Build loop

```bash
make ext-deps PRESET=<preset>
make deps PRESET=<preset>
make build PRESET=<preset>
make test PRESET=<preset>
make smoke PRESET=<preset>
make run PRESET=<preset>
```

`make build` and `make test` do not re-package dependencies. `make deps` writes `build/<preset>/.deps.stamp` and reruns when `conan/conanfile.py`, `conan/conan.lock`, or the preset profile changes. Re-run it after `make update-deps`, changing `../tpl` or `../tobus`, or `make clean`.

The multi-step targets (`deps`, `lint`, `lock`, `lock-check`, `rules-check`, `coverage`, and `smoke`) are Python 3 standard-library scripts under `scripts/`. They use `python3` on Linux and `python` on Windows; set `PYTHON=<executable>` to override it.

For the inner loop, build and run one domain's tests:

```bash
make quick DOMAIN=brain PRESET=<preset>
```

Before a code commit, run the complete gate:

```bash
make gate PRESET=<preset>
```

The gate formats, builds, tests, lints, and runs `rules-check` (the domain rule catalog must match the rows that generate it and cite only test cases that exist). Lint runs on the clang-22 toolchain; CI lints on Linux and builds/tests on Windows. On Windows, `LINT_SKIP=1` is an explicit local opt-out, and CI performs the first lint there.

## Conan and lockfiles

After changing `conan/conanfile.py`, regenerate and commit the lockfile:

```bash
make lock PRESET=gcc-15-debug
```

`make lock` is the one explicit refresh: it resolves the graph unlocked with Conan `--update`, so ranges pick up what ConanCenter has today. CI runs `make lock-check` on every pull request and push instead, and that never updates: it resolves against the committed lock (`--lockfile`, `--lockfile-partial`, `--lockfile-clean`) and compares the name/version closure, so a newer ConanCenter release (`openssl/3.6.5` against a locked `3.3.2`) cannot fail a PR that changed nothing — only a `conanfile.py` that disagrees with the lock does. The lock includes ConanCenter recipes and transitive packages. `aw_tpl`, `aw_tobus`, and the pinned TDLib recipe remain outside the lock by design; `make install` records the packaged sibling commits. One blind spot by construction: a direct requirement added or removed while another package still provides it (`civetweb` through `prometheus-cpp`) leaves the closure unchanged and is not reported — the lock would not change either.

## Warnings and sanitizers

First-party targets use `-Wall -Wextra -Wpedantic -Wshadow -Wconversion -Wsign-conversion` or `/W4 /permissive-`. CI treats warnings as errors; local builds default to warnings without errors.

Linux-only sanitizer and coverage targets use GCC presets:

```bash
make asan
make tsan
make coverage
```

A sanitizer failure blocks the change that introduced it. TSan failures caused by the container refusing to disable ASLR are infrastructure failures, not passes.

## Architecture rules

Read [`ARCHITECTURE.md`](ARCHITECTURE.md) before changing `lib/`. Events cross domain boundaries through `aw::tobus::IEventBus`; domains do not call one another directly. Dependencies are injected from `app/`, and platform-specific code stays in `lib/shared/platform`.

The business rules — who may talk to the bot, what is filtered, rate-limited or refused — are cataloged by stable `RULE-*` ID in [`DOMAIN_RULES.md`](DOMAIN_RULES.md): change one only in a task that names its ID and updates the entry and its tagged test in the same commit.

Use [`CONTRIBUTING.md`](CONTRIBUTING.md) for branch, commit, and pull request rules. Use [`DEPENDENCIES.md`](DEPENDENCIES.md) when adding a library or changing its version/license.
