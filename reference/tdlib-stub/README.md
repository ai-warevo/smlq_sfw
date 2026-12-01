# reference/tdlib-stub — OUTDATED

> **Do NOT use this as a starting point for new code.**
> This is a reference implementation extracted from the official TDLib C++ example.
> It demonstrates how TDLib works (QR auth, phone+SMS, 2FA, session persistence, coroutines)
> but does NOT follow the event-driven architecture described in `docs/PROJECT_CONTEXT.md`.

## What's here

| File | Purpose |
|---|---|
| `src/main.cpp` | Monolithic entry point — TDLib client, AuthManager, DataCache wired via raw callbacks |
| `src/td_client.cpp` | TDLib async client wrapper with coroutine-based `send_query()` |
| `src/auth_manager.cpp` | Full auth state machine (QR / phone / 2FA / session persistence) |
| `src/data_cache.cpp` | User/chat name lookup (thread-safe, mutex-protected) |
| `include/td_client.hpp` | `TdClient` class — `run_loop()`, `send_query()`, `set_update_handler()` |
| `include/auth_manager.hpp` | `AuthManager` — `handle_update()`, `set_on_auth_complete()` |
| `include/data_cache.hpp` | `DataCache` — user/chat name lookup |
| `include/async/task.hpp` | Minimal C++ coroutine `Task<T>` — basic implementation |
| `data/xz/` | More sophisticated async library (`when_all`/`when_any`/`ThreadPool`) — from xzero/async-task |

## What to learn from it

- **TDLib integration pattern:** how `set_update_handler` dispatches updates by `td_api` type
- **Auth flow:** QR → phone → 2FA → `authorizationStateReady`
- **Coroutine usage:** `co_await client.send_query(...)` pattern
- **Signal handling:** SIGINT/SIGTERM → stop TDLib loop cleanly
- **Session persistence:** `data/tdlib_db/` contains the serialized session

## What to NOT copy

- ❌ Monolithic `main()` — everything wired together
- ❌ Direct callback wiring — use Event Bus instead
- ❌ `Channel::sendText/sendPhoto/sendVoice` — use `SendMessageCommand`
- ❌ `if (platform == discord)` — use namespace routing
- ❌ C++20 — target is C++23

## Building (for reference only)

```bash
cd reference/tdlib-stub
cmake -B build -DCMAKE_CXX_COMPILER=clang-18
cmake --build build
```

Requires TDLib C++ SDK installed (`find_package(Td REQUIRED)`).
