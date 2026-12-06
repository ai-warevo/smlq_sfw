# 064 — Split the authentication and prompt tests, tag them by rule

## Context

Fourth step of the test split: the login path. The authorization state machine, the QR link, the phone-number login, the rejected-credential retry and the prompt thread are one area with one set of fixtures (`BlockingProvider` for the stop-during-prompt case).

## Scope

Create `tests/test_auth.cpp` (authorization state transitions; auth state reported to telemetry; QR link validated before it reaches the renderer; QR link never reaches the log; a configured phone number logs in by code and 2FA through the provider; a phone number Telegram rejects is terminal and names `telegram.phone`; a rejected `setTdlibParameters` is terminal; the `tdlib_db_key` cases; a command to an unauthorized channel is rejected with its trace and code) and `tests/test_auth_prompt.cpp` with `BlockingProvider` (WaitCode asks the provider; WaitPassword sends the whole line; unavailable input is terminal; a throwing provider fails closed; a rejected password is asked again; the attempt limit; an expired code is terminal; stop during a pending prompt is bounded). Tags from `docs/DOMAIN_RULES.md`: `RULE-ACCESS-07` for the retry rule, `RULE-CONTENT-04` for the unauthorized command, `RULE-CONTENT-07` for the secrets cases.

## Acceptance Criteria

- [ ] The two new files exist; those cases and `BlockingProvider` are gone from `test_tg_channel.cpp`; no other case is touched.
- [ ] Each moved case carries the `[RULE-…]` tag of the rule(s) it pins, as uppercase-hyphenated Catch2 tags.
- [ ] The ctest list (`-N`) is identical to the pre-split list captured by 062.
- [ ] `make quick DOMAIN=channel_tg PRESET=clang-22-libcxx-debug` passes.
- [ ] `make gate PRESET=clang-22-libcxx-debug` passes.

## Dependencies

- After 063. `no_console()` and `husband_config()` come from `channel_fixture.hpp`.

## Deliverable

Two focused authentication test files with rule tags; the test list unchanged.
