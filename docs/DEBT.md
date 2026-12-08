# Debt

A `ponytail:` marker is a deliberate shortcut with a known ceiling — not a TODO and not a bug: the code works today
and the better version is written down instead of half-built. `scripts/gen_debt.py` generates the table below from
every marker under `app/` and `lib/`, and `make debt-check` fails the gate when the two disagree. Paying a debt means
deleting the marker and regenerating this page in the same commit, so the row goes with it.

10 markers

| Marker | File:line | Ceiling | Upgrade path |
|---|---|---|---|
| `config.cpp` | `lib/core/src/config.cpp:420` | the DOM and the file text keep unwiped secret copies | read the file in app or grant the edge |
| `handler.hpp` | `lib/domains/brain/include/brain/handler.hpp:220` | a throw inside co_spawn strands its group count | make add transactional in aw::tpl. |
| `tg_channel_auth.cpp` | `lib/domains/channel_tg/src/channel/tg_channel_auth.cpp:264` | TDLib and the tty keep their own copies | mlock/PR_SET_DUMPABLE if a core dump enters scope. |
| `tg_channel_factory.hpp` | `lib/domains/channel_tg/src/channel/tg_channel_factory.hpp:40` | 3 s is a fixed value | a telegram.* setting only if an operator must tune the stop timeout. |
| `tg_channel_impl.hpp` | `lib/domains/channel_tg/src/channel/tg_channel_impl.hpp:88` | no send is queued, so a third part in the burst window is lost | queue it if a feature needs more. |
| `console_line.cpp` | `lib/shared/platform/src/win32/console_line.cpp:14` | never exercised on a real Windows console, so input never arrives | implement with ReadConsoleW. |
| `private_dir.cpp` | `lib/shared/platform/src/win32/private_dir.cpp:12` | never tightens the DACL, so tightened stays false | SetNamedSecurityInfoW once CI can assert it. |
| `process.cpp` | `lib/shared/platform/src/win32/process.cpp:76` | no timeout, so a hung child blocks the caller | add one if run_command ever launches a daemon. |
| `terminal_echo.cpp` | `lib/shared/platform/src/win32/terminal_echo.cpp:14` | no echo-off, so a Windows login echoes the password | SetConsoleMode once a console is exercised. |
| `qr_code.cpp` | `lib/shared/qr/src/qr_code.cpp:158` | the standard's remainder bits are left light | write them if the check counts every module. |
