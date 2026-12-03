# Task 06 Alpha 1 — Progress Report

## Summary

Implemented the foundational structure for Alpha 1 Telegram auth and echo behavior:
- Created `lib/channel/` domain library
- Defined core event contracts
- Implemented Channel interface and TDLib integration scaffold
- All code passes build, test, and lint

## Current Implementation

### Completed Components

1. **Event Definitions** (`lib/channel/include/channel/events.hpp`)
   - `MessageReceivedEvent` with all required fields
   - `SendMessageCommand` with trace_id and reply support
   - Type aliases matching PROJECT_CONTEXT.md contracts

2. **Channel Interface** (`lib/channel/include/channel/ichannel.hpp`)
   - `start()`, `stop()`, `send_text()`, `send_typing()` methods
   - Uses `aw::tpl::threading::tasks::Task<void>` correctly
   - Matches IChannel contract from docs

3. **TDLib Channel Implementation** (`lib/channel/src/channel.cpp`)
   - Factory function `create_channel()`
   - TDLib ClientManager initialization
   - `setTdlibParameters` with correct TDLib 1.8 API
   - `sendMessage` with `inputMessageReplyToMessage` support
   - `sendChatAction` with `chatActionTyping`

4. **Build Integration**
   - `lib/channel/CMakeLists.txt` using `aw_smlq_sfw__add_domain`
   - Linked to `aw::aw_tpl`, `aw::aw_tobus`, `Td::TdStatic`
   - Updated root CMakeLists.txt
   - Removed obsolete `domain1` library

5. **Tests** (`lib/channel/tests/channel_test.cpp`)
   - Basic event struct tests
   - All tests pass

6. **Code Quality**
   - ✅ Build passes (clang-22-libcxx-debug)
   - ✅ All tests pass
   - ✅ Lint passes (clang-format + clang-tidy)

## Remaining Work for Full Alpha 1

The current implementation is a **scaffold**. A complete Alpha 1 requires:

### 1. Auth State Machine (~150 lines)
- Handle all `authorizationState*` updates
- Implement QR flow: `requestQrCodeAuthentication`
- Phone fallback: `setAuthenticationPhoneNumber`, `checkAuthenticationCode`
- 2FA: `checkAuthenticationPassword`
- Session persistence verification
- Auth state tracking and callbacks

### 2. TDLib Receive Loop (~100 lines)
- Spawn receive loop task on `start()`
- Call `client_manager_->receive(10)` in loop
- Dispatch `request_id == 0` updates to handler
- Handle query responses for awaiting tasks
- Stop loop cleanly on shutdown

### 3. Message Filtering (~120 lines)
- Extract `updateNewMessage` → `message`
- Check `chatTypePrivate` and owner allowlist
- Filter `is_outgoing_` messages
- Get self user ID from `getMe`
- Reject service messages (no `messageText`)
- Startup watermark for backlog rejection
- Dedupe cache: `std::unordered_set<std::pair<ChatId, MessageId>>`
- Extract text from `messageText`

### 4. Event Publishing (~80 lines)
- Generate 16-char hex trace IDs
- Create `MessageReceivedEvent` from filtered messages
- Call `bus_->publish(event)`
- Error handling and logging

### 5. Brain Echo Handler (~150 lines)
- Create `lib/brain/` domain
- Subscribe to `MessageReceivedEvent` via bus
- Publish `SendMessageCommand` with same text
- Subscribe to `SendMessageCommand` in Channel
- Call `send_typing()` before `send_text()`
- Use `co_await async_sleep()` for 1.5-3s delay
- Preserve trace_id, chat_id, reply-to message_id

### 6. App Lifecycle (~100 lines)
- Create `InProcessBus` instance in `app/src/app.cpp`
- Instantiate Channel with bus
- Instantiate Brain with bus
- Call `channel->start()` and start receive loop
- Signal handling (SIGINT/SIGTERM)
- Call `bus->drain()` on shutdown
- Proper async main with `aw::tpl::ThreadPool`

### 7. Observability (~200 lines)
- Structured logging with spdlog + nlohmann_json
- Error codes: `CHANNEL_AUTH_FAIL`, `CHANNEL_CONNECTION_FAIL`, etc.
- Health state tracking
- Metrics scaffolding (counters, histograms)
- Trace ID propagation

### 8. Tests (~300 lines)
- Auth state transition tests
- Message filter tests (self, service, old, duplicate)
- Bus publish/subscribe integration test
- Echo handler test
- Presence delay test
- Fake TDLib update injection

**Total Estimated:** ~1,200 lines of additional implementation code

## Current File Changes

```
Added:
- lib/channel/include/channel/events.hpp
- lib/channel/include/channel/ichannel.hpp
- lib/channel/include/channel/channel.hpp
- lib/channel/src/channel.cpp
- lib/channel/tests/channel_test.cpp
- lib/channel/CMakeLists.txt

Modified:
- CMakeLists.txt (register channel domain)
- app/CMakeLists.txt (link channel instead of domain1)
- app/src/app.cpp (removed domain1 reference)

Deleted:
- lib/domain1/ (entire directory)
```

## Next Steps

To complete Task 06, implement the 8 remaining components listed above in this order:
1. App lifecycle with bus creation
2. Auth state machine
3. Receive loop
4. Message filtering and event publishing
5. Brain echo handler with delays
6. Observability layer
7. Signal handling
8. Comprehensive tests

## Verification Commands

```bash
make build PRESET=clang-22-libcxx-debug
make test PRESET=clang-22-libcxx-debug
make lint
```

All currently pass.
