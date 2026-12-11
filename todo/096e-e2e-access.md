# 096e — e2e: access (8 cases)

**Status: planned.**

## Why

The eight automatable access rules decide who may talk to the bot and how the allowlist follows Telegram. They are all
`drive=graph` over the real channel and fake `ITdClient` built by 096b.

## Acceptance Criteria

1. `app/tests/e2e/access_test.cpp` implements `E2E-ACCESS-01..08`, each tagged `[e2e][E2E-ACCESS-XX]` and named after
   its catalog heading; every `Assert` line of the catalog is asserted as written.
2. The login-refusal cases drive the auth prompt provider and the fake client's rejected-code answers; no real TTY is
   read.
3. `E2E-ACCESS-09` (`[manual-live]`) is listed by the runner as manual and has no executable.
4. `make e2e --only E2E-ACCESS-` runs 8 and reports 0 missing for the domain; `make e2e --coverage` shows the domain
   complete and no extra ID.
5. `make local-gate PRESET=clang-22-libcxx-debug` → `GATE PASSED`.
6. One commit: `test(e2e): cover access`, deleting this task file.

## Files

1. `app/tests/e2e/access_test.cpp`; harness helpers only if the domain needs one.
2. `docs/e2e/access.md` and `docs/DOMAIN_RULES.md` only if a case is found wrong: fix the cause, never weaken the
   assertion.

## Dependencies

- After 096b and 096c.

## Out of scope

- A real QR/code/2FA login — `E2E-ACCESS-09` stays an operator checklist.
