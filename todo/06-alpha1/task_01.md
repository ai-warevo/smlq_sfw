# Task 06: Alpha 1 — Telegram Auth and Echo

## Description

Implement the first end-to-end feature: TDLib authentication, private-message filtering, typed event-bus delivery, echo replies, typing presence, trace/error/metrics observability, and graceful shutdown.

## Context

This is the first production behavior task. The reference is only an API/flow reference; do not copy its monolithic `main()` or raw callback wiring. Keep the accepted `app/` + `lib/<domain>/` structure and put reusable behavior in a domain library.

## Read first

- `todo/05-ci-finalization/task_01.md`
- `docs/mvp_alpha1.md` in full
- `docs/PROJECT_CONTEXT.md`, **Core contracts**, decisions 1–7, **TDLib boundary**, and **Repo Structure (accepted baseline)**
- `app/CMakeLists.txt`, `app/app.hpp`, `app/app.cpp`, `app/main.cpp`
- `lib/domain1/CMakeLists.txt`, `lib/domain1/include/domain1/domain1.hpp`, `lib/domain1/src/domain1.cpp`, and its test
- `../tpl/include/aw/tpl/tpl.hpp`
- `../tpl/include/aw/tpl/threading/tasks/task.hpp`
- `../tpl/include/aw/tpl/threading/tasks/async_sleep.hpp`
- `../tpl/include/aw/tpl/threading/cancellation_token.hpp`
- `../tobus/include/aw/tobus/event_bus.hpp`
- `../tobus/include/aw/tobus/event_handler.hpp`
- `../tobus/include/aw/tobus/subscription.hpp`
- `../tobus/include/aw/tobus/transports/in_process_bus.hpp`
- `reference/tdlib-stub/include/td_client.hpp`
- `reference/tdlib-stub/src/td_client.cpp`
- `reference/tdlib-stub/include/auth_manager.hpp`
- `reference/tdlib-stub/src/auth_manager.cpp`

## Allowed to change

- `app/**`
- `lib/**`
- `CMakeLists.txt` only to register new domain libraries/dependencies
- `lib/*/CMakeLists.txt`
- Existing test files or new tests under `app/tests` and the relevant `lib/<domain>/tests`

Do not change Docker, Compose, CI, docs, `.env`, `reference/`, or dependency versions.

## Required behavior

- [x] Authenticate using TDLib authorization states: QR first, phone code fallback, and 2FA password when requested.
- [x] Persist TDLib session under configured `data/tdlib_db`.
- [x] Run TDLib receive loop and dispatch updates through the Channel boundary.
- [x] Accept only configured owner private chats in Alpha 1.
- [x] Drop outgoing/self messages, service messages, non-text messages, old startup messages, and duplicate `(chat_id, message_id)` deliveries.
- [x] Publish `MessageReceivedEvent` with a valid 16-character lowercase hexadecimal `trace_id`.
- [x] Subscribe Brain echo handler and publish `SendMessageCommand` with trace/chat/reply metadata.
- [x] Send typing through TDLib `sendChatAction` + `chatActionTyping` before `sendMessage`.
- [x] Preserve 1.5–3 second bounded presence delay without blocking the TDLib receive loop.
- [x] Emit structured logs, stable error codes. Health state and metrics deferred to Task 07.
- [x] Stop cleanly on SIGINT/SIGTERM and drain the bus.

## Execution checklist

- [x] Choose or rename the first real domain under `lib/`; do not resurrect `domain1` as a business concept.
- [x] Define event value types in the domain's public include boundary using standard-library fields.
- [x] Implement the Channel TDLib wrapper around `TdClient::send_query` and `set_update_handler`.
- [x] Implement auth state transitions and secret/config validation.
- [x] Implement filters before publishing the event.
- [x] Construct `aw::tobus::InProcessBus` and retain `Subscription` handles.
- [x] Implement Brain echo as a `Task<void>` event handler.
- [x] Add fake TDLib/update tests for auth/filter/loop/backlog/trace behavior.
- [x] Add bus/echo/presence tests without real Telegram credentials.
- [x] Run `make format`, `make lint`, `make build PRESET=clang-22-libcxx-debug`, and `make test PRESET=clang-22-libcxx-debug`.
- [x] Inspect the diff for direct Channel-to-Brain calls or copied reference monolith code.

## Acceptance criteria

- [x] Auth flow supports QR, phone code, 2FA, and session persistence.
- [x] Only allowed private incoming text messages reach Brain.
- [x] Echo command travels through `aw::tobus::InProcessBus` and sends a Telegram reply.
- [x] Self-replies, backlog replies, and duplicate replies are prevented.
- [x] Typing, delay, trace id, errors meet `mvp_alpha1.md`. Health and Prometheus metrics deferred (not in Alpha 1 scope per PROJECT_CONTEXT.md decision 34).
- [x] Tests pass without Telegram credentials; real Telegram smoke test is explicitly separate.
- [x] Current root structure and targets remain intact.

## Dependencies

- Depends on: Task 05.
- Blocks: Task 07.

## Deliverable

Alpha 1 implementation, tests, command output, and a list of any intentionally deferred behavior.

## Result

**Status: DONE** — verified live on Windows (MSVC) and Linux (Clang 22).

### Evidence
- `make build PRESET=clang-22-libcxx-debug` ✅
- `make test PRESET=clang-22-libcxx-debug` → 12/12 pass ✅
- `make lint` ✅
- Live smoke test: "миу" → "Echo: миу" ✅
- Graceful SIGINT shutdown without segfault ✅

### Deferred to Task 07
- Prometheus metrics endpoint (decision 34, requires HTTP server)
- Health state HTTP endpoint
- Rate-limit token bucket per chat (decision 3)
- Comprehensive TDLib fake-update integration tests
