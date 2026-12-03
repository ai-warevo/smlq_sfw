# 044 — Test hooks and TDLib headers are part of the production channel's public surface

- **Priority:** Low
- **Category:** Architecture / Encapsulation

## Affected files & line numbers

- `lib/channel_tg/src/tg_channel.cpp:59` — `class TgChannel : public IChannel, public testing::IChannelTestHooks`.
- `lib/channel_tg/src/tg_channel.cpp:169-181` — setters such as `set_authorized`, `set_self_user_id`, `set_startup_time` compiled into the shipped binary.
- `lib/channel_tg/src/tg_channel.cpp:513-525` — `make_test_channel`, `make_trace_id_for_test` in the production translation unit.
- `lib/channel_tg/include/channel_tg/testing.hpp:8` — a public header that includes `td/telegram/td_api.h`.
- `lib/channel_tg/src/tg_channel.cpp:506-511` — raw `new` plus `static_cast` to return the interface pointer.
- `cmake/aw_smlq_sfw__add_domain.cmake:15-20` — every dependency is linked `PUBLIC`.
- `lib/channel_tg/CMakeLists.txt:13`, `app/CMakeLists.txt:20` — `Td::TdStatic` propagates to, and is linked directly by, the app.

## Problem

The production object carries a second vtable and mutators whose only purpose is to let tests bypass authorisation and the startup watermark. TDLib types leak through a public include directory, so any target linking `channel_tg` can include TDLib, which weakens the rule that the adapter is the only TDLib-aware code. The seam exists because there is no client abstraction (task 032).

## Risk

Low today; the hooks are an attractive shortcut for future production code ("just call `set_authorized`"), and the leaked include path makes accidental TDLib coupling in other domains compile.

## Acceptance Criteria

- [ ] After task 032, tests drive `TgChannel` through its constructor-injected client and `IChannelTestHooks` is deleted; any remaining test-only header lives outside the public include directory.
- [ ] `create_channel` uses `std::make_unique` with an implicit upcast.
- [ ] `aw_smlq_sfw__add_domain` accepts `PRIVATE_DEPS`; `Td::TdStatic` is private to `channel_tg`; `app/CMakeLists.txt` no longer links TDLib directly.
- [ ] A header check (or a compile test) shows that including `td/telegram/td_api.h` from `brain` or `app` fails.
