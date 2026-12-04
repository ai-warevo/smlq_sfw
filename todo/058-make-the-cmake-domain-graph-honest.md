# 058 — `DEPS` publish more than the interfaces use, and nothing stops a cycle

- **Priority:** Medium
- **Category:** Build / Architecture

## Affected files & line numbers

- `lib/brain/CMakeLists.txt:11` — `smlq_sfw::telemetry` is a public `DEP`; only `src/orchestrator.cpp:4` includes `telemetry/logger.hpp`, no `brain` header does.
- `lib/channel_tg/CMakeLists.txt:12` — same: `telemetry/logger.hpp` is included from `src/tg_channel.cpp` and `src/td_client.cpp` only; `include/channel_tg/tg_channel.hpp` includes `core/*` and `aw/tobus/event_bus.hpp` only.
- `lib/llm/CMakeLists.txt:7` — `smlq_sfw::net` is a public `DEP`; no `llm` header or source includes `net/` at all (the domain is a stub, see [046](046-stub-libs-and-commented-out-api.md)).
- `cmake/aw_smlq_sfw__add_domain.cmake` — registers targets without recording the domain graph; CMake accepts cyclic `target_link_libraries` between static libraries silently, so `core → telemetry → core` would configure and build.
- `docs/ARCHITECTURE.md` § Module Dependencies — documents the current lists; must change with them.

## Problem

`DEPS` means "these headers reach every consumer". For `brain` and `channel_tg` that advertises `telemetry/logger.hpp` and `telemetry/metrics.hpp` to `app` through two domains that never expose a telemetry type, and `llm` advertises `net/` it does not use. The rule "a domain's `DEPS` contains only `core`, `aw::aw_tobus` and infrastructure" (`AGENTS.md` § No direct cross-domain calls) is therefore false on disk, and a reader of the CMake files cannot tell the sanctioned logging include from a real coupling.

Nothing checks the rule. A planning step that adds `smlq_sfw::telemetry` to `core`'s `DEPS` creates a cycle that CMake links without complaint, and the first symptom is a link order bug or an ODR violation far from the cause.

## Risk

- `app` and every future consumer of `brain` / `channel_tg` compile against `telemetry`'s public headers they are not supposed to see, so an include that violates the boundary builds.
- A `core → telemetry` cycle introduced during a feature lands undetected.

## Acceptance Criteria

- [ ] `smlq_sfw::telemetry` is in `PRIVATE_DEPS` of `brain` and `channel_tg`; `smlq_sfw::net` is in `PRIVATE_DEPS` of `llm` (or the `llm` stub is deleted by 046 first). The domain unit tests still build: `aw_smlq_sfw__add_domain` already links `PRIVATE_DEPS` into `<domain>_tests`.
- [ ] `app/tests/tdlib_leak_probe.cpp` and the CTest case `tdlib_headers_are_private_to_channel_tg` still pass.
- [ ] `aw_smlq_sfw__add_domain` appends each `DOMAIN_NAME` to a global property; a function called at the end of the root `CMakeLists.txt` walks `LINK_LIBRARIES` of every domain (normalising `smlq_sfw::x` → `x`, ignoring every other target) and calls `message(FATAL_ERROR)` on a cycle, printing the path, and on any `smlq_sfw::` entry in `core`'s links.
- [ ] A scratch configure that adds `smlq_sfw::telemetry` to `core`'s `DEPS` fails with that message; the edit is reverted before commit.
- [ ] `docs/ARCHITECTURE.md` § Module Dependencies table matches the new lists; the sentence that points at this task is removed.
- [ ] `make gate PRESET=clang-22-libcxx-debug` and `make test PRESET=gcc-15-debug` pass.
