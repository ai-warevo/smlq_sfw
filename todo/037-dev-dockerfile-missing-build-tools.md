# 037 — Development image lacks tools required by the documented workflow

- **Priority:** Medium
- **Category:** Build / Developer environment

> Derived from reading the Dockerfile, Makefile, and TDLib build files; the image was not built during this audit.

## Affected files & line numbers

- `docker/Dockerfile:13-31` — package list: no `gperf`, no `clang-22` toolchain, no `clang-format-22` / `clang-tidy-22`, no `gcovr`.
- `docker/Dockerfile:37` — `make ext-deps` builds TDLib in this image.
- `conan/recipes/tdlib/conanfile.py:28-30` — `gperf` is a tool requirement on Windows only.
- `.github/workflows/on_wfd__release.yml:70` — the sanitizer job installs `gperf` explicitly, confirming the need on Linux.
- `Makefile:14-16,88-97` — `make lint` needs `clang-format-22` / `clang-tidy-22` and prints "SKIP" with exit 0 when they are absent.
- `Makefile:123-125` — `make coverage` needs `gcovr`.
- `AGENTS.md:22-27,152` — the mandatory local sequence uses `PRESET=clang-22-libcxx-debug` and `make lint`.
- `docker/Dockerfile:4` — base image referenced by mutable tag.

Evidence: `../td/tdutils/generate/CMakeLists.txt:25-29` stops configuration with `FATAL_ERROR "Could NOT find gperf"` on non-cross builds.

## Problem

The TDLib build step in the image needs `gperf`, which is not installed. Even with it, the container cannot run the checks `AGENTS.md` requires before every change: the mandated preset's compiler is missing, lint silently reports success without running, and coverage aborts.

## Risk

The development container cannot be built or cannot reproduce CI; "lint passed" inside it means nothing.

## Acceptance Criteria

- [ ] `docker build --target dev -f docker/Dockerfile .` succeeds from a clean cache.
- [ ] Inside the container, `make format && make build && make test && make lint` run for the preset documented in `AGENTS.md`, and `make coverage` runs.
- [ ] `gperf` is declared for Linux builds of the TDLib recipe or installed in every image that builds it.
- [ ] `make lint` fails, instead of skipping, unless an explicit opt-out variable is set.
- [ ] The base image is pinned by digest or dated tag.
