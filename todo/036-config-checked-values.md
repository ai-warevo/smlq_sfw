# 036 — core: configuration is decoded checked and an endpoint is a type

**Status: decided, not implemented.**

## Why

`doc.get<Config>()` sends every integer field through nlohmann's `get_arithmetic_value`, which converts a JSON float to the target integer with a bare `static_cast`: `"api_id": 1.9` becomes `1` silently, `"max_size_mb": 1e100` is an out-of-range float-to-integer conversion (UB), and huge integers wrap (`"api_id": 4294967297` becomes `1` and passes `> 0`). A typo'd credential or quota then runs as if it were valid. The base-URL rule rejects only a literal space, so tabs, CR and LF pass; `user:pass@` userinfo passes too, and the endpoint is logged at Debug, which persists a password the operator put in the URL. `metrics_bind`'s host is not checked until the exposer throws mid-start, and the whole config file is read and parsed with no bound.

## Acceptance Criteria

1. Integral keys are decoded checked: a JSON float or an integer outside the target type is `config_invalid` naming the key (implemented by pre-validation before `get<Config>()` or by checked `from_json`); tests cover `api_id: 1.9`, `api_id: 4294967297`, `auth_max_attempts: 2.5`, `max_size_mb: 1e100`, plus the invalid-type case that already works.
2. `core::Endpoint` is a value object (construction validates the `http`/`https` scheme, a non-empty host, no userinfo, no query/fragment/trailing slash, no control bytes; `str()`/`view()`); `LlmConfig.endpoint` and `HttpMockConfig.endpoint` become `Endpoint`, `LlamaClientOptions.endpoint` keeps a `std::string` built from `str()`, and the runtime's Debug line prints the type (userinfo impossible by construction). Tests pin each rejection and a valid `host:port`/IPv6 URL.
3. `core::MetricsBind` parses `host:port` (IPv6 brackets included) and validates the port at parse time; `Config.metrics_bind` becomes the type, and `Telemetry::create` receives its `str()`. Tests cover the existing rules plus a malformed host.
4. The config file is capped at 1 MiB (`file_size` before the read), mapped to a config error, and `std::bad_alloc`/`std::length_error` from the read or parse are caught as config errors instead of escaping as exit 3; a test uses a 2 MiB file.
5. `docs/CONFIGURATION.md` § validation lists the new rejections (float and oversized integers, endpoint userinfo and control bytes, the file cap).
6. `make local-gate PRESET=clang-22-libcxx-debug` → `GATE PASSED`.
7. One commit: `fix(core): configuration is decoded checked, an endpoint is a type`, deleting this task file.

## Files

1. `lib/core/include/core/config.hpp`, `lib/core/src/config.cpp`.
2. `lib/core/tests/config_test.cpp`, `tests/config_validation_test.cpp`, `tests/config_llm_test.cpp`.
3. `app/src/runtime.cpp` (the `str()` hand-off and the Debug line); `app/tests/config_loader_test.cpp` if it constructs the endpoint.
4. `docs/CONFIGURATION.md`.

## Out of scope

Typing the secret fields (028-030; blocked by the layer rule); strong id types (`UserId`/`ChatId`/`MessageId`/`TraceId` are aliases by owner decision, and the ids come from TDLib); a configuration schema library.
