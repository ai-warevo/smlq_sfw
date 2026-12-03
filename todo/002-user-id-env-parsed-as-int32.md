# 002 — `TG_HUSBAND_ID` is parsed as a 32-bit int and silently becomes 0

- **Priority:** Critical
- **Category:** Correctness / Configuration / Access control

## Affected files & line numbers

- `app/src/env.cpp:12-20` — `get_env_int_or` uses `std::stoi` and swallows every exception with `catch (...)`.
- `app/include/app/env.hpp:13-14` — the helper's contract returns `int`.
- `app/src/app.cpp:65` — `tg_cfg.husband_user_id = get_env_int_or("TG_HUSBAND_ID", 0);`
- `lib/core/include/core/config.hpp:23` — the target field is `UserId` (`std::int64_t`).
- `app/tests/env_test.cpp:29-30` — a test asserts that an out-of-range value falls back silently.

## Problem

Telegram user ids are 64-bit values (up to 52 significant bits) and ids above `2147483647` are common for accounts registered in recent years. For such an id `std::stoi` throws `std::out_of_range`, the `catch (...)` returns the fallback `0`, and nothing is logged. The owner is then not on the allowlist (`tg_channel.cpp:418-420` skips id `0`).

`std::stoi` also accepts partial input: `"123abc"` parses as `123`, and leading whitespace and a sign are accepted, so a typo yields a different, valid-looking user id.

## Risk

- Owner with a large id: the bot ignores its own owner (if the account has other contacts) or, with an empty contact list, accepts everyone (task 001). Both outcomes are silent.
- A mistyped id grants owner-level trust to an unrelated Telegram account.

## Acceptance Criteria

- [ ] User ids are parsed with a 64-bit, full-match parser (`std::from_chars` over the whole string) into `core::UserId`.
- [ ] An unset, empty, non-numeric, partially numeric, non-positive, or out-of-range `TG_HUSBAND_ID` is a startup error: logged at `Critical` naming the variable, and the process exits non-zero before TDLib starts (see task 007).
- [ ] Unit tests cover `"5000000000"` (accepted, exact value preserved), `"123abc"`, `" 42"`, `"-1"`, `"0"`, `""`, and a 20-digit value (all rejected).
- [ ] `env_test.cpp:29-30` no longer asserts a silent fallback for user ids.
