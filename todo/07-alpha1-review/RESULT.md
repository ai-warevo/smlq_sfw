# Task 07 — Alpha 1 Review: RESULT

## Status: DONE

## Commands run

```
make format
make build PRESET=clang-22-libcxx-debug   # 23/23 targets
make test  PRESET=clang-22-libcxx-debug   # 19/19 pass
make lint                                  # clean
```

## Contracts verified

| Item | Status | Notes |
|------|--------|-------|
| `MessageReceivedEvent` / `SendMessageCommand` fields | ✅ | trace_id, chat_id, message_id, text, reply_to all present |
| `EventHandler<T>` returns `Task<void>` | ✅ | all bus subscribers in app.cpp and brain |
| `EventBusConfig::on_error` wired | ✅ | app.cpp:75 |
| `drain()` on shutdown | ✅ | tg_channel.cpp stop() co_awaits drain() |
| TDLib auth calls match reference | ✅ | QR → phone → 2FA, getAuthorizationState kickstart |
| Filters before publish | ✅ | accept_message() runs before bus_->publish() |
| No direct Channel-to-Brain calls | ✅ | all communication via InProcessBus |
| Logs do not expose api_hash or 2FA password | ✅ | only len= logged for password |
| QR link in log | ✅ | required for operator to open/scan |
| Tests pass without credentials | ✅ | 19/19, no TDLib session needed |
| Root structure intact | ✅ | app/ + lib/ layout preserved |

## Defects found and fixed

### 1. Double `break;` (dead code)
**File:** `lib/channel_tg/src/tg_channel.cpp:369`  
**Fix:** removed the duplicate `break;`

### 2. Data race on `next_query_id_`
**File:** `lib/channel_tg/src/tg_channel.cpp`  
**Problem:** `next_query_id_++` called from receive_thread (handle_update) and tpl pool (send/send_typing) simultaneously.  
**Fix:** changed `std::uint64_t next_query_id_` to `std::atomic<std::uint64_t> next_query_id_`

### 3. Missing NOLINT for `std::system` in `render_qr_code`
**File:** `lib/channel_tg/src/tg_channel.cpp:425`  
**Fix:** added `bugprone-command-processor` to existing NOLINT comment

### 4. `LOG_LEVEL` parse missing explicit `else` for INFO
**File:** `app/src/app.cpp`  
**Fix:** added `else { SetLevel(Info) }` so invalid/unknown values default to Info

## Tests added

### `lib/channel_tg/tests/test_message_filter.cpp`
- trace_id format contract (16 lowercase hex chars)
- allowlist empty → accept all
- allowlist non-empty → reject unlisted
- private chat detection (positive chat_id)
- MessageReceivedEvent struct copy preserves trace_id
- SendMessageCommand carries reply_to_message_id

### `lib/brain/tests/test_orchestrator.cpp`
- InProcessBus delivers MessageReceivedEvent to subscriber
- InProcessBus delivers SendMessageCommand with correct trace_id and reply_to

## Deferred (not blocking Alpha 2)
- Prometheus metrics endpoint (decision 34)
- Health state HTTP endpoint
- Rate-limit token bucket per chat (decision 3)
- TDLib fake-update integration tests (require TDLib mock fixture)
