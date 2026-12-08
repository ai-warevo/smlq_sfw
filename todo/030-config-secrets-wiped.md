# 030 — The config's secret copies are wiped by their owners

**Status: decided, not implemented.** Builds on the platform primitives landed in `feat(platform): a wipe
primitive and a move-only secret string` (`platform::SecretString`, `platform::wipe_string`, `platform::wipe_memory`).

## Why

`api_hash`, `phone`, the proxy link and the DB key survive in several owners with no wipe: the decoded `db_key_` and the channel's `config_` copy for the process lifetime, the temporary `ProxyConfig` in `setup_proxy` (copied into TDLib and freed intact), the app's `Config` (duplicated by a copy-assignment at `app/src/config_loader.cpp:59`). The nlohmann DOM and the file text inside `core::parse_config` cannot be wiped at all while `core` links no `smlq_sfw::` module — that residual is recorded, not hidden.

## Acceptance Criteria

1. `TgChannel::db_key_` becomes `platform::SecretString`; `open()` moves the decoded bytes in (`platform::SecretString(std::move(*key))`) and immediately wipes `config_.tdlib_db_key` (the hex value is never needed again); the encryption-info log prints `db_key_.view().size()`; `send_params()` assigns `std::string{db_key_.view()}`.
2. `~TgChannel` wipes `config_.api_hash`, `.phone`, `.proxy` and the remaining `.tdlib_db_key` through `platform::wipe_string`, after the threads are joined and the client is gone.
3. The proxy is handed over, not copied: build `proxy_label_` first, then `make_td_proxy(std::move(*proxy))`; `make_td_proxy(core::ProxyConfig)` takes by value and moves `server`/`secret`/`username`/`password` into the `td_api` objects. The existing `addProxy` test (server, port, mtproto secret, no secret in the log) passes unchanged.
4. `app::load_config` moves instead of copying (`cfg = std::move(*loaded)`); a new `app::wipe_config_secrets(core::Config&)` (declared in `app/include/app/config_loader.hpp`) wipes the four Telegram secret strings; `app::run()` calls it through a scope guard after `run_with_signals` on both the normal and the exception path; `app/include/app/runtime.hpp` states that a host holding the config wipes it the same way. One unit test pins the helper: the four fields empty, `api_id`/`tdlib_db_path` untouched.
5. One `ponytail:` marker at `core::parse_config` records the residual — the config file text and the nlohmann DOM's secret strings are freed unwiped because `core` may not link `platform`; upgrade: move the file read to `app` or grant the edge. `docs/DEBT.md` is regenerated.
6. `docs/CONFIGURATION.md`'s secret policy gains one sentence (validated once, each owner wipes its copies when it no longer needs them, TDLib keeps its own for the session); `docs/ARCHITECTURE.md` § Configuration gets the same one-liner.
7. The `RULE-CONTENT-07` catalog and its pins are unchanged (behaviour does not change); the `db_key`/proxy tests keep their "reaches TDLib, never the log" assertions.
8. `make local-gate PRESET=clang-22-libcxx-debug` → `GATE PASSED`; `make asan && make tsan` (destructor and lifetime order changed).
9. One commit: `refactor: the config's secret copies are wiped by their owners`, deleting this task file.

## Files

1. `lib/domains/channel_tg/src/channel/tg_channel_impl.hpp`, `src/channel/tg_channel.cpp`, `src/channel/tg_channel_auth.cpp`, `src/auth/auth_helpers.hpp`, `src/auth/auth_helpers.cpp`.
2. `app/src/config_loader.cpp`, `app/src/app.cpp`, `app/include/app/config_loader.hpp`, `app/include/app/runtime.hpp`, `app/tests/config_loader_test.cpp`.
3. `lib/core/src/config.cpp` (the marker only), `docs/DEBT.md` (regenerated), `docs/CONFIGURATION.md`, `docs/ARCHITECTURE.md`.

## Out of scope

Typing `core::TelegramConfig`'s fields (blocked by the layer rule; this task does not change it); TDLib's copies; `mlock`; a `SecretString` in `core` (no `platform` link).
