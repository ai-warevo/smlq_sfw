# 096f — e2e: the inbound filter (12 cases)

**Status: planned.**

## Why

Thirteen cases pin every reason a message is not answered, its drop line and its counter. `E2E-CHAT-01` is the 096b
smoke; this task closes the rest.

## Acceptance Criteria

1. `app/tests/e2e/inbound_filter_test.cpp` implements `E2E-CHAT-02..13`, each tagged `[e2e][E2E-CHAT-XX]`, asserting
   the quoted drop lines byte-for-byte with their placeholder bindings, the `tg_messages_received_total` deltas, the
   `media_received_total` series and the database rows.
2. The cases reuse the shared channel ids and helpers of 096b; media cases drive the voice-note attachment and the
   fake transcriber where the catalog needs hearing.
3. `make e2e --only E2E-CHAT-` runs 13 (including the 096b smoke) and reports 0 missing; coverage shows the domain
   complete and no extra ID.
4. `make local-gate PRESET=clang-22-libcxx-debug` → `GATE PASSED`.
5. One commit: `test(e2e): cover the inbound filter`, deleting this task file.

## Files

1. `app/tests/e2e/inbound_filter_test.cpp`; `harness`/`channel_rig` helpers if a case needs a new one.
2. `docs/e2e/inbound-filter.md` only if a case is found wrong.

## Dependencies

- After 096b and 096c.

## Out of scope

- Vision/image description and the Seeing rules, which the catalog marks `planned`.
