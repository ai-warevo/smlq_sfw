# 006 — QR rendering interpolates server-supplied text into a shell command

- **Priority:** High
- **Category:** Security / Command injection

## Affected files & line numbers

- `lib/channel_tg/src/tg_channel.cpp:474-484` — `std::system(fmt::format("qrencode -t ANSIUTF8 \"{}\"", link))`, with `NOLINTNEXTLINE(cert-env33-c,concurrency-mt-unsafe,bugprone-command-processor)` silencing the checks that flag it.
- `lib/channel_tg/src/tg_channel.cpp:231-237` — called on the TDLib receive thread.
- `lib/channel_tg/tests/test_tg_channel.cpp:232-235` — the unit test executes the real shell command.

## Problem

`link` arrives from the network via TDLib and is placed inside double quotes of an `sh -c` command line. Double quotes do not neutralise `$(...)`, backticks, `\`, or a closing `"`, so the string is a command-injection sink at a trust boundary. Today the value is a base64url token, which is the only thing preventing exploitation; nothing in the code enforces that.

Secondary defects of the same line: the binary is resolved through `PATH`; the call blocks the receive thread for the lifetime of the child; unit tests spawn a shell and depend on whether `qrencode` is installed on the host.

## Risk

Arbitrary command execution as the bot user (with access to the TDLib session directory) if the link ever contains shell metacharacters, through a protocol change, a TDLib bug, or a hostile test DC.

## Acceptance Criteria

- [ ] No shell is involved: `qrencode` is started with an argument vector (`posix_spawn`/`execvp`, `CreateProcess` on Windows) or the QR is rendered in-process.
- [ ] The link is validated against `^tg://login\?token=[A-Za-z0-9_-]+$` before any use; a non-matching link is rejected and logged at `Error` without echoing its content.
- [ ] The renderer is injected into `TgChannel`, so unit tests use a fake and spawn no process.
- [ ] A test passes `tg://login?token=$(touch /tmp/smlq_pwn)` and `tg://login?token=x";touch /tmp/smlq_pwn;"` and asserts that the file is not created and the link is rejected.
- [ ] The `NOLINTNEXTLINE` at `tg_channel.cpp:477` is removed.
