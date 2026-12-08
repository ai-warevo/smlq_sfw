# 029 — channel_tg: the login credential is one secret string from console to TDLib

**Status: decided, not implemented.** Builds on the platform primitives landed in `feat(platform): a wipe
primitive and a move-only secret string` (`platform::SecretString`, `platform::wipe_string`, `platform::wipe_memory`).

## Why

The typed code and 2FA password are the highest-value secrets the process handles, and today the value is copied at least three times: `platform::read_console_line` returns a `std::string`, the prompt thread gets an `optional<std::string>` and passes `seam(value)` — a copy of the optional that is never wiped — and the seam copies again into TDLib's request. `prompt_thread.cpp` zeroes its own copy with a volatile loop and records that the rest is out of reach (`docs/DEBT.md`). `read_console_line` also accumulates an arbitrarily long line one byte at a time.

## Acceptance Criteria

1. `platform::read_console_line` returns `std::optional<platform::SecretString>`; every early return (stop requested, EOF, bad fd, poll error) wipes the partial accumulator through a scope guard; the local is moved into the returned container (the rvalue constructor wipes the source); a line longer than 1 KiB returns `std::nullopt` (the caller already reads that as "no console"). The Win32 stub returns `nullopt` unchanged. `platform_test.cpp` and `posix_test.cpp` compare `.view()`.
2. `channel_tg::auth_input_fn` returns `std::optional<platform::SecretString>`; `prompt_seam_fn` takes `std::optional<platform::SecretString>` by value; `PromptThread::run` moves the value into the seam (one owner) and `secure_clear` with its volatile loop is deleted; `console_auth_input` returns what `read_console_line` gave it.
3. `request_prompt`'s seam makes TDLib's owned copy explicit: `make_object<td_api::checkAuthenticationCode>(std::string{value->view()})`, and the same for the password. No unwiped local is created, and the log still names only the credential kind.
4. Tests updated wherever the seam type appears (`channel_fixture.hpp`, `tests/testing.hpp`, `test_auth.cpp`, `test_auth_prompt.cpp`, `test_prompt_thread.cpp`); the existing assertions that the typed value reaches TDLib (code, password, proxy secret) stay unchanged; one `static_assert(!fmt::is_formattable_v<platform::SecretString>)` pins the compile-time log barrier; the existing `[secrets][RULE-CONTENT-07]` cases keep passing.
5. The `prompt_thread.cpp:21` marker is replaced by one at the handover: the terminal driver and TDLib keep their own copies, and `mlock`/`PR_SET_DUMPABLE` are the upgrade if a memory dump enters the threat model; `docs/DEBT.md` is regenerated with `python3 scripts/gen_debt.py`.
6. `docs/ARCHITECTURE.md` § Domain Boundaries (the console paragraph) says the prompt thread owns the answer as a `platform::SecretString` and the container wipes it when the seam returns.
7. `make local-gate PRESET=clang-22-libcxx-debug` → `GATE PASSED`; `make asan && make tsan` (the prompt thread's lifetime is touched).
8. One commit: `refactor(channel_tg): the login credential is one secret string from the console to TDLib`, deleting this task file.

## Files

1. `lib/shared/platform/include/platform/console_line.hpp`, `src/posix/console_line.cpp`, `src/win32/console_line.cpp`.
2. `lib/domains/channel_tg/src/auth/credential.hpp`, `src/auth/prompt_thread.hpp`, `src/auth/prompt_thread.cpp`, `src/channel/tg_channel.cpp`, `src/channel/tg_channel_auth.cpp`.
3. `lib/shared/platform/tests/platform_test.cpp`, `tests/posix_test.cpp`; `lib/domains/channel_tg/tests/channel_fixture.hpp`, `tests/testing.hpp`, `tests/test_auth.cpp`, `tests/test_auth_prompt.cpp`, `tests/test_prompt_thread.cpp`.
4. `docs/ARCHITECTURE.md`, `docs/DEBT.md` (regenerated).

## Out of scope

TDLib's own copy and the terminal line discipline; `mlock`; a credential value object per prompt kind (the state machine already asks for one credential at a time and the seam closes over the kind).
