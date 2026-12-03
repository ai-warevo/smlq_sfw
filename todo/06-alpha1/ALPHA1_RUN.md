# Alpha 1: TDLib Auth + Echo

## Prerequisites

```sh
export TG_API_ID="<your_app_id>"
export TG_API_HASH="<your_app_hash>"
# Optional:
export TG_DB_PATH="data/tdlib_db"
```

Obtain API credentials at https://my.telegram.org/apps.

## Build & Run

```sh
make build PRESET=clang-22-libcxx-debug
./dist/clang-22-libcxx-debug/bin/smlq_sfw
```

## Expected behavior

1. Auth starts → prints QR link to stderr
2. Scan QR in Telegram mobile (Settings → Devices → Link Desktop Device)
3. After auth, bot echoes incoming private messages with "Echo: <text>"
4. Typing indicator shows before reply
5. Reply delay: 1.5–3.0 sec

Stop with Ctrl+C (graceful shutdown).

## Logs

Structured JSON logs to stdout. Default level: `Info`. For verbose:

```cpp
// in app.cpp after Logger::Init:
tel::Logger::SetLevel(tel::LogLevel::Debug);
```

## Test

```sh
make test PRESET=clang-22-libcxx-debug
```

Alpha 1 tests are contract placeholders; full TDLib mocking beyond MVP scope.
