# 060 — Move OS-specific code into `lib/platform`

- **Priority:** Medium
- **Category:** Portability / Architecture

## Affected files & line numbers

- `app/src/app.cpp:25-27, 45-79, 104-109, 210-214, 224-229` — `#ifndef _WIN32` / `#ifdef _WIN32` around SIGINT/SIGTERM handling (`sigaction` + `SA_RESETHAND` vs `std::signal`), plus live `NOLINT(hicpp-deprecated-headers,modernize-deprecated-headers)` and dead `NOLINT(cert-err33-c)` comments (`cert-*` is globally disabled in `.clang-tidy`).
- `app/tests/app_test.cpp:27-29, 254-289` — `<csignal>` include and the SIGTERM test case wrapped in `#ifndef _WIN32`.
- `lib/telemetry/src/logger.cpp:9-11, 36-39` — `windows.h` and `SetConsoleOutputCP` / `SetConsoleCP(CP_UTF8)`.
- `lib/channel_tg/src/tg_channel.cpp:37-43, 140-156, 173-220, 225-240` — `posix_spawnp` / `waitpid` for `qrencode`, `poll()` + `read(STDIN_FILENO)` console read, `isatty` / `tcgetattr` / `tcsetattr` echo guard, each behind `#ifndef _WIN32` with an empty Win32 fallback.

## Audit — every non-guard `#if*` in `app/` and `lib/`

| Location | OS primitive | Disposition |
|---|---|---|
| `app/src/app.cpp:25-79, 104-109, 210-229` | SIGINT/SIGTERM install with previous-handler save, restore, reset-to-default | → `platform/signal` |
| `app/tests/app_test.cpp:27-29, 254-289` | `<csignal>` + SIGTERM test guarded by `#ifndef _WIN32` | **Drop the guard**: `std::raise` and `<csignal>` are standard C++ and the Win32 shim installs through `std::signal`; Windows verification stays with todo 055 |
| `lib/telemetry/src/logger.cpp:9-11, 36-39` | console code page → UTF-8 | → `platform/console_utf8` |
| `lib/channel_tg/src/tg_channel.cpp:37-43, 140-156` | `posix_spawnp` + `waitpid` (`qrencode`) | → `platform/process` |
| `lib/channel_tg/src/tg_channel.cpp:173-197` | `poll()`-bounded line read from stdin | → `platform/console_line` |
| `lib/channel_tg/src/tg_channel.cpp:199-220` | terminal echo disable/restore RAII guard | → `platform/terminal_echo` |
| `lib/channel_tg/src/tg_channel.cpp:225-240` | `console_auth_input` (prompt + echo guard + line read) | stays in `channel_tg`, guard-free |
| `app/tests/tdlib_leak_probe.cpp:3-5` | `#if __has_include(<td/telegram/td_api.h>)` | feature probe, not a platform check — keep |
| every other hit (44) | `#ifndef <NAME>_HPP` include guards | keep |

Out of scope (POSIX-only **without** any `#ifdef`, owned by todo 055): `app/tests/env_test.cpp` (`::setenv` / `::unsetenv`) and `lib/telemetry/tests/metrics_test.cpp` (BSD sockets).

## Problem

Platform branches sit inside the files that carry business logic: `app.cpp` alternates `sigaction` with `std::signal` five times, `tg_channel.cpp` carries four guards plus a block of POSIX headers, and `logger.cpp` includes `windows.h`. Every guard is a path no CI job compiles (todo 055), so the Win32 halves are dead weight that cannot be verified, and the NOLINT noise that comes with `<signal.h>` rubs off on code that has nothing to do with signals.

## Risk

A new primitive added under the next `#ifndef _WIN32` keeps widening the unverified surface, and a behaviour change to the shutdown path has to be made twice — once per branch — with no test telling the two apart.

## Design

### New domain `lib/platform` — `DEPS: none`, links nothing, logs nothing

`telemetry` links `platform` (console code page), so a `platform → telemetry` edge would close a domain cycle. Callers log what the primitives return; `platform` itself never calls `tel::*`.

Namespace `aw::smlq_sfw::platform`. One primitive per trio; never combine unrelated primitives in one file.

| File (under `lib/platform/`) | API |
|---|---|
| `include/platform/signal.hpp` + `src/posix/signal.cpp` + `src/win32/signal.cpp` | `using SignalHandler = void (*)(int) noexcept;` · `class ScopedSignalHandlers` (RAII pimpl `std::unique_ptr<State>`: installs `handler` for SIGINT + SIGTERM and restores the previous handlers on destruction; POSIX uses `sigaction` with `SA_RESETHAND`, Win32 `std::signal`) · `void reset_signal_handlers_to_default() noexcept` |
| `include/platform/console_utf8.hpp` + `src/{posix,win32}/console_utf8.cpp` | `void enable_utf8_console() noexcept` (POSIX: no-op) |
| `include/platform/process.hpp` + `src/{posix,win32}/process.cpp` | `int run_command(std::span<const std::string> argv) noexcept` — exit code, negative when the process could not be spawned, waited for or exited normally; never a shell. Win32 returns `-1` carrying the existing `ponytail:` note (todo 055) |
| `include/platform/console_line.hpp` + `src/{posix,win32}/console_line.cpp` | `std::optional<std::string> read_console_line(std::stop_token stop)` — Win32 returns `std::nullopt` carrying the existing `ponytail:` note |
| `include/platform/terminal_echo.hpp` + `src/{posix,win32}/terminal_echo.cpp` | `class ScopedEchoOff { explicit ScopedEchoOff(bool disable) noexcept; ~ScopedEchoOff(); /* copy deleted */ }` — Win32 no-op carrying the existing `ponytail:` note |

### Caller changes

- `app/src/app.cpp`: drop `<csignal>`, `<signal.h>`, the four install/restore helpers and `SignalStopSource::reset_to_defaults()`. `run_with_signals` constructs `platform::ScopedSignalHandlers scoped_handlers{on_signal};` and calls `platform::reset_signal_handlers_to_default()` when `stop_source.signal_number() != 0` (replaces the `dynamic_cast<SignalStopSource*>` + forwarder; behaviour-identical because `ManualStop::signal_number()` is always 0). `g_signal_number` and `on_signal` stay — the shutdown decision is `app`'s.
- `lib/telemetry/src/logger.cpp`: `platform::enable_utf8_console();` as the first statement of `Logger::Init`, `windows.h` include gone.
- `lib/channel_tg/src/tg_channel.cpp`: delete `read_console_line`, `no_echo_guard` and the POSIX include block; `render_qr_code` becomes `run_command({"qrencode", "-t", "ANSIUTF8", link})` plus the unchanged link fallback; `console_auth_input` is prompt + `ScopedEchoOff` + `read_console_line`, without guards.
- `app/tests/app_test.cpp`: unconditional `#include <csignal>` and an unconditional SIGTERM test case.

### CMake

- `cmake/aw_smlq_sfw__add_domain.cmake`: new multi-value argument `PLATFORM_SOURCES`. For every `<name>` append `src/win32/<name>.cpp` when `WIN32`, else `src/posix/<name>.cpp`; `FATAL_ERROR` at configure time when the selected twin is missing (Linux CI never compiles the win32 file, so a forgotten twin must fail the configure).
- `lib/platform/CMakeLists.txt`: `aw_smlq_sfw__add_domain(platform PLATFORM_SOURCES signal console_utf8 process console_line terminal_echo TEST_SOURCES tests/platform_test.cpp)`; `if(NOT WIN32) target_sources(platform_tests PRIVATE tests/posix_test.cpp)`.
- Root `CMakeLists.txt`: `add_subdirectory(lib/platform)` before `lib/telemetry`.
- `lib/telemetry/CMakeLists.txt`, `lib/channel_tg/CMakeLists.txt`: `PRIVATE_DEPS smlq_sfw::platform`; `app/CMakeLists.txt`: `PRIVATE smlq_sfw::platform`.
- `lib/platform/tests/platform_test.cpp` (always built): signal — `SIG_IGN` before, construct, `std::raise(SIGTERM)` hits the handler, `reset_signal_handlers_to_default()` → `signal(SIGTERM, SIG_DFL) == SIG_DFL`, scope exit restores `SIG_IGN`; `read_console_line` with stop already requested → `nullopt`; `ScopedEchoOff` on a non-tty is a no-op; `run_command({"smlq_sfw_no_such_binary"}) < 0`. `tests/posix_test.cpp` (`NOT WIN32`): `run_command({"true"}) == 0`, `run_command({"false"}) == 1`; `read_console_line` on a pipe turns `"hello\r\n"` into `"hello"` and returns `nullopt` at EOF.

### Makefile

`make lint` fails on any `.cpp` under `app`/`lib` that is in no CMake target, and the other OS's sources never are on this host. `CPP_SOURCE_FILES` therefore excludes them: `OTHER_OS_SRC := $(if $(filter Windows_NT,$(OS)),posix,win32)` and `-not -path '*/src/$(OTHER_OS_SRC)/*' -not -name '$(OTHER_OS_SRC)_test.cpp'`. The `quick` help line lists `platform`.

### Documentation (same commit)

- `AGENTS.md`: layout entry `lib/platform/`; rule: OS-specific code lives only in `include/platform/<name>.hpp` + `src/{posix,win32}/<name>.cpp`, one primitive per file, selected by `PLATFORM_SOURCES`; `platform` links and logs nothing; no `#ifdef _WIN32` anywhere else.
- `docs/ARCHITECTURE.md`: directory block; dependency table (`platform | — | —`, telemetry and channel_tg gain `platform` under `PRIVATE_DEPS`, app gains it); graph (`platform ─→ nothing`); allowed edges; `PLATFORM_SOURCES` paragraph in Build and Test.

## Acceptance Criteria

- [ ] The 15 platform files, `lib/platform/CMakeLists.txt` and the two tests exist; `app/src/app.cpp`, `app/tests/app_test.cpp`, `lib/telemetry/src/logger.cpp` and `lib/channel_tg/src/tg_channel.cpp` contain no `#if*` directive.
- [ ] The guard grep prints nothing:
  `grep -rnE '^\s*#\s*(if|ifdef|ifndef|elif)\b' app lib --include='*.cpp' --include='*.hpp' | grep -vE '_HPP\b' | grep -vE '/src/(posix|win32)/' | grep -v tdlib_leak_probe.cpp`
- [ ] `make quick DOMAIN=platform PRESET=clang-22-libcxx-debug` passes and `make gate PRESET=clang-22-libcxx-debug` ends with `GATE PASSED`.
- [ ] CMake and Makefile are touched: `make test PRESET=gcc-15-debug` passes. Signal handling and shutdown are touched: `make asan && make tsan` pass (`failed to set personality` / `unable to disable ASLR` means the container blocks TSan — stop and report, it is not a pass).
- [ ] No new `NOLINT`, no `.clang-tidy` change, no test weakened; the ARCHITECTURE dependency table mirrors every `CMakeLists.txt`.

## ponytail: unverified Win32 halves

The `src/win32/*.cpp` files compile only on Windows, which CI never builds (todo 055). They are deliberately minimal — `std::signal` shims and fail-closed stubs that keep the process honest — not a Windows port. Upgrade path: enable the Windows CI job in todo 055, or drop the MSVC presets and delete the halves.
