# 042 — "Strong" id types are plain aliases of `std::int64_t` / `std::string`

- **Priority:** Low
- **Category:** Type safety / Conventions

## Affected files & line numbers

- `lib/core/include/core/types.hpp:10-13` — `using UserId = std::int64_t;` (same for `ChatId`, `MessageId`); `using TraceId = std::string;`.
- `AGENTS.md:92-95` — "Use strong aliases … Never use raw `int64_t` or `std::string` for IDs at module boundaries."
- `lib/core/include/core/error.hpp:42-44` — `Error::trace_id` is `std::string`.
- `lib/channel_tg/include/channel_tg/testing.hpp:46`, `lib/channel_tg/src/tg_channel.cpp:41,444` — trace ids produced and held as `std::string`.
- `lib/channel_tg/tests/test_tg_channel.cpp:24-27,50,70` — ids as raw `std::int64_t`.

## Problem

The aliases are the same type: passing a `MessageId` where a `ChatId` is expected compiles, as does any arithmetic between them. `TraceId` is documented as "exactly 16 lowercase hexadecimal characters" and nothing checks it. The convention in `AGENTS.md` therefore describes a guarantee the compiler does not give.

## Risk

Argument-order mistakes between chat, user, and message ids are invisible; the risk grows with the storage and LLM interfaces that take several ids.

## Acceptance Criteria

- [ ] Either the ids become distinct types (a minimal tagged wrapper with explicit construction, comparison, hashing, and `fmt` formatting) and a compile-fail check shows `ChatId` is not convertible to `MessageId`; or `AGENTS.md` is reworded to "aliases" and the claim of strength is removed.
- [ ] `TraceId` construction validates the 16-hex-character format, or the format statement is removed from `types.hpp:13`.
- [ ] One trace-id generator lives in `core`, used by the channel and by tests.
