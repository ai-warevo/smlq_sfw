# 028 — Platform: a wipe primitive and a move-only secret string

**Status: decided, not implemented.**

## Why

Nothing in the tree can zero a buffer the optimizer may not elide: `prompt_thread.cpp` hand-rolls a volatile loop and records that it is the debt (`docs/DEBT.md`). Every secret copy the process frees today — the typed login code, the 2FA password, the decoded session key, the config's `api_hash`/`phone`/`proxy`/`tdlib_db_key` — goes back to the allocator intact. And every one of them is a plain `std::string`, so `fmt::format("{}", …)` compiles for a secret.

This task adds the two primitives the next two tasks build on: the OS-guaranteed wipe (`platform::wipe_memory`, the trio the AGENTS OS rule requires) and a move-only container that owns a secret and wipes it when it dies (`platform::SecretString`, the playground's `SecretData` without its mock-auth domain primitives). A type with no `fmt::formatter` cannot be logged, so the barrier is a compile error, not a review rule.

## Acceptance Criteria

1. `lib/shared/platform/include/platform/wipe_memory.hpp`: `void wipe_memory(void*, std::size_t) noexcept`; the comment records that the compiler cannot elide the stores; a null pointer or zero size is a no-op. No `std::span` overload (no caller).
2. `lib/shared/platform/src/posix/wipe_memory.cpp` uses `::explicit_bzero` from `<cstring>`; `lib/shared/platform/src/win32/wipe_memory.cpp` uses `::SecureZeroMemory` from `<windows.h>`; `wipe_memory` joins `PLATFORM_SOURCES` in `lib/shared/platform/CMakeLists.txt`, so a missing twin fails the configure and no `#ifdef` appears outside the two TUs.
3. `lib/shared/platform/include/platform/secret_string.hpp` declares `SecretString`: default (empty), `explicit SecretString(std::string&&)` (moves and wipes the source, which matters for a short value the move copied out of SSO storage), `explicit SecretString(std::string_view)` (copies; literals and tests), move ctor/assign leave the source empty, copy deleted, `~SecretString() noexcept` wipes, `view()`/`empty()`, no conversion operators. Plus `void wipe_string(std::string&) noexcept`, which wipes `capacity()` bytes and clears — the one place that decides capacity over size (documented as the libc++/libstdc++/MSVC-friendly choice).
4. `lib/shared/platform/tests/platform_test.cpp`: `wipe_memory` zeroes a filled buffer and accepts null/0; `wipe_string` leaves the string empty; `SecretString` views its value, the string_view constructor works, a move leaves the source empty, and `static_assert`s pin move-only plus "not convertible to `std::string_view`". No test dereferences a destroyed buffer (UB); a comment says the wipe itself is the primitive's case.
5. `docs/CODING_CONVENTIONS.md` gains **§ Secrets in memory**: a secret held in RAM is a `platform::SecretString`; a plain `std::string` that must hold one is wiped with `wipe_string` at its owner; never a copy that outlives the handover; a secret type carries no formatter, so formatting it is a compile error; TDLib, the terminal driver and swap are out of reach. `AGENTS.md` gains one router bullet pointing at that section.
6. `make local-gate PRESET=clang-22-libcxx-debug` → `GATE PASSED`; `make test PRESET=gcc-15-debug` (the diff touches `CMakeLists.txt`).
7. One commit: `feat(platform): a wipe primitive and a move-only secret string`, deleting this task file.

## Files

1. `lib/shared/platform/include/platform/wipe_memory.hpp`, `include/platform/secret_string.hpp` (new).
2. `lib/shared/platform/src/posix/wipe_memory.cpp`, `src/win32/wipe_memory.cpp` (new).
3. `lib/shared/platform/CMakeLists.txt`, `lib/shared/platform/tests/platform_test.cpp`.
4. `docs/CODING_CONVENTIONS.md`, `AGENTS.md`.

## Out of scope

`mlock` and core-dump suppression (a hostile dump is not in the threat model yet); a `consumed()` flag on `SecretString` (single-owner move semantics is the read-once mechanism here — the value is handed over once and the container wipes when the seam returns); a `std::span` wipe overload.
