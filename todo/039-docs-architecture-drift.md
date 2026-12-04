# 039 — Architecture and agent documents describe a different code base

- **Priority:** Medium
- **Category:** Documentation

## Affected files & line numbers

- `docs/ARCHITECTURE.md:19-21` — `app.hpp` as `int run(Config)` and `app/src/main.cpp`; actual: `int run(int, std::span<char*>)` and `app/main.cpp`.
- `docs/ARCHITECTURE.md:35,72-74` — `ILlmClient`, `ITtsClient`, `IImageGen`; actual: `ILLMClient`, `ITTSClient`, `IImageClient` (`lib/core/include/core/llm/illm_client.hpp:26,34,42`).
- `docs/ARCHITECTURE.md:60-62,83-84` — omit `testing.hpp`, `test_tg_channel.cpp`, `test_message_filter.cpp`, `test_echo.cpp`, `test_orchestrator.cpp`, `app/src/env.cpp`; call the echo handler "pending".
- `docs/ARCHITECTURE.md:91-105` — dependency graph: ~~says `core → aw::tpl + aw::tobus` and `telemetry → spdlog`; CMake has `core → aw_tpl` (`lib/core/CMakeLists.txt:7`) and `telemetry → core + spdlog + fmt` (`lib/telemetry/CMakeLists.txt:7-9`)~~ — fixed: the table now mirrors every `DEPS` / `PRIVATE_DEPS` list.
- `docs/ARCHITECTURE.md:113-120` — ~~"filters (owner, …)" and "TgChannel subscribes to commands"; actual filter is husband + contacts, and subscriptions are created in `app/src/app.cpp:71-84`. Same claim in `lib/channel_tg/include/channel_tg/tg_channel.hpp:13`.~~ — fixed: the flow names husband + contacts, and since 057 `TgChannel` really does subscribe in `start()`; the header comment says so.
- `docs/ARCHITECTURE.md:126` — "JSON structured output".
- `docs/ARCHITECTURE.md:135-158` — `config.toml`.
- `docs/ARCHITECTURE.md:164-177` — "`make` runs the full pipeline", `make docker-build`, `make docker-make`; the default goal is `help` (`Makefile:43`) and the Docker targets do not exist.
- `docs/ARCHITECTURE.md:179` — "All 11 tests pass".
- `docs/ARCHITECTURE.md:183-195` — items 3–9 marked TODO although implemented.
- `AGENTS.md:17`, `docs/PROJECT_CONTEXT.md:316,329`, `docs/mvp_infra.md:41` — a `reference/` directory that is not in the repository.
- `docs/PROJECT_CONTEXT.md:301-312`, `docs/mvp_infra.md:22-33` — `lib/domain1`, `conanfile.txt`, `app/app.hpp`.
- `docs/PROJECT_CONTEXT.md:119-135,166-176` — flat event structs and `IChannel::send_text`; actual events nest `IncomingMessage` / `OutgoingMessage` and the method is `send`.
- `README.md:89-93` vs `AGENTS.md:24-25` — different primary preset.

## Problem

`AGENTS.md` instructs every contributor and agent to read `docs/ARCHITECTURE.md` before changing `lib/`. That document's file map, interface names, dependency graph, configuration mechanism, build commands, and status section are wrong.

## Risk

Changes are planned against interfaces and files that do not exist; automated agents follow stale instructions literally.

## Acceptance Criteria

- [ ] Each listed statement is corrected or deleted; the "Next Steps" section reflects the real state.
- [ ] The dependency graph matches the `DEPS` lists in the `CMakeLists.txt` files.
- [ ] No tracked document refers to `reference/`, `lib/domain1`, `config.toml`, or non-existent Make targets, unless the item is added.
- [ ] `PROJECT_CONTEXT.md` contract snippets match the headers in `lib/core/include/core/`, or are marked as target design with the differences listed.
- [ ] README and AGENTS name the same primary preset.
