# 037 — platform: every OS half fails closed and bounds what it reads

**Status: decided, not implemented.**

## Why

The Win32 `ensure_private_directory` creates the directory and returns success without touching its ACL, so the TDLib session — the account's authorisation key — is readable by any local user on a shared Windows host; with the default empty `tdlib_db_key`, TDLib's published default key applies. That is the opposite of the fail-closed rule for an unexercised Windows half. Three smaller gaps are in the same module: POSIX `waitpid` is not EINTR-safe (the installed handlers do not set `SA_RESTART`, so a signal leaves a zombie), the Win32 `run_command` ignores failed conversions and a failed wait, and `CaptureStream` dereferences a null `FILE*` and ignores a failed restore.

## Acceptance Criteria

1. Win32 `ensure_private_directory` creates (or fixes) an owner-only DACL for the leaf and reports `tightened`, verified by `win32_test.cpp`; if the ACL call fails it returns an error (never "success, unprotected"), and the `ponytail:` note is removed.
2. POSIX `run_command` retries `waitpid` on `EINTR` and still returns -1 for any other failure.
3. Win32 `run_command` fails (-1) on a zero `MultiByteToWideChar` result or a failed `WaitForSingleObject`, sizes the conversion from `size_t`, and keeps the existing success path; `win32_test.cpp` covers a failed conversion where it can be forced.
4. `CaptureStream` treats a null `FILE*` as inert (`valid()` false), checks the restore `dup2`, and documents the destructor's best effort; `platform_test.cpp` covers the null case.
5. The Windows halves compile and pass in the Windows CI job (this host can run the POSIX cases only, and the task says so); `make local-gate PRESET=clang-22-libcxx-debug` → `GATE PASSED`; `make test PRESET=gcc-15-debug`.
6. One commit: `fix(platform): every OS half fails closed and bounds what it reads`, deleting this task file.

## Files

1. `lib/shared/platform/src/win32/private_dir.cpp`, `src/posix/process.cpp`, `src/win32/process.cpp`, `src/posix/fd_stream.cpp`, `src/win32/fd_stream.cpp` if its half needs the same guard.
2. `lib/shared/platform/include/platform/fd_stream.hpp` (the `valid()` doc if added), `tests/win32_test.cpp`, `tests/platform_test.cpp`.

## Out of scope

`run_command`'s environment inheritance (test-only today; documented); `mlock`; the Windows echo-off for the login prompt (its own recorded debt).
