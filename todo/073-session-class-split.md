# 073 — Split the session class across three files and finish the catalog

## Context

After 067–072 the business rules, the limiters, the roster, the bookkeeping and the prompt thread are units of their own; what remains of `TgChannel` is the session: the lifecycle state machine, the receive loop and its exception boundary, the shutdown steps, the authorization state flow, the connect windows, the proxy and session-key setup, the dispatcher and the send path. These genuinely share one thread and a handful of atomics — an `AuthFlow` extracted with callbacks back into the channel would be a single-implementation interface with four callbacks, so the class stays one class.

The remaining ~1,400 lines do not need to be one translation unit. A class may be defined once in a private header and its member functions defined in several `.cpp` files, split by what they do.

## Scope

- `src/tg_channel_impl.hpp` — declares `class TgChannel` once: the public `IChannel` overrides, the members, the private helpers as declarations. It stays private to the module (not under `include/`), file-local no more, but reachable only through `make_channel`, which stays in `tg_channel_factory.hpp`.
- `src/tg_channel.cpp` — lifecycle (`start`, `stop_accepting`, `stop`, `~TgChannel`, `open`, the receive loop, `receive_one`, `iteration_failed`, `shutdown_step`), the command subscriptions, `create_channel` / `make_channel`, the dispatcher `handle_update_impl` and the terminal/authorization marks.
- `src/tg_channel_auth.cpp` — `handle_auth_state`, `handle_auth_error`, `reject_auth_state`, `parameters_remedy`, `send_params`, `setup_proxy`, `unreachable_hint`, the QR link path.
- `src/tg_channel_traffic.cpp` — `send`, `send_typing`, the request path (`send_request`, `send_tracked_request`, `reject_send`, `reject_unauthorized`, `have_client`), `handle_query_response`, `handle_request_error`, `handle_request_success`, `handle_send_outcome`, `handle_new_message`. `have_client` also settles RULE-CONTENT-05's gap (the catalog's Gaps): the lifecycle makes its false branch unreachable, so either give it a seam a test can produce and pin it, or retire the guard and the rule in the same commit.

Pure move of method bodies; no member changes type, no log line changes. The "owner" column of `docs/DOMAIN_RULES.md` is updated to the unit that decides each rule after the whole series.

## Acceptance Criteria

- [ ] The four files exist; `tg_channel.cpp` no longer defines the class; every production `.cpp` under `lib/domains/channel_tg/src/` is at most 500 physical lines and carries a one-line responsibility comment at the top.
- [ ] The public API is unchanged (`create_channel` in `include/channel_tg/tg_channel.hpp`, `IChannel`), `Td::TdStatic` stays private to the domain, and `src/td_client.cpp` remains the only translation unit that includes `td/telegram/Client.h` (the `app/tests/tdlib_leak_probe.cpp` guard still compiles).
- [ ] Receive-loop threading, prompt-thread shutdown (now `PromptThread`), lifecycle transitions, request tracking by kind, the bounded pending tables, provisional-send trace correlation and the explicit close ordering are unchanged: the 79 integration cases pass unchanged.
- [ ] `docs/DOMAIN_RULES.md`'s owner column names the unit and function that decides each `implemented` rule after the series.
- [ ] `docs/ARCHITECTURE.md` § Directory Structure (the `channel_tg` tree) and § Constructor Injection seam table, and `docs/PROJECT_CONTEXT.md` tree, list the new files.
- [ ] `make quick DOMAIN=channel_tg PRESET=clang-22-libcxx-debug` passes.
- [ ] `make gate PRESET=clang-22-libcxx-debug` passes.
- [ ] Threads, shutdown and synchronization are touched: `make asan PRESET=gcc-15-asan` and `make tsan PRESET=gcc-15-tsan` are run and their results recorded; a host-caused failure is reported, not treated as a pass.
- [ ] CMake and `.cpp` changed: `make test PRESET=gcc-15-debug` passes.

## Dependencies

- After 072.

## Deliverable

`TgChannel` declared once in a private header with its session split across three cohesive translation units, the catalog's owner column finalised, and the docs' trees current.
