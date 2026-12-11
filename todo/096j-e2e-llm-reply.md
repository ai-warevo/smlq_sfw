# 096j — e2e: the model reply and the outbound rules (12 cases)

**Status: planned.**

## Why

Nine cases read the WireMock double's request log and retry count; three are graph cases on the outbound policy. This
task wires both drives for one domain.

## Acceptance Criteria

1. `app/tests/e2e/llm_graph_test.cpp` implements `E2E-LLM-10..12` on the channel rig; `scripts/e2e/process/llm_reply.py`
   implements `E2E-LLM-01..09` on the process harness of 096d, using the existing mappings in
   `tools/wiremock/mappings/` and the catalog's markers.
2. Every `action:` assertion reads the double's `__admin/requests` (attempt count, body) or the trace, as the catalog
   specifies; no new WireMock mapping is added unless a case proves one missing, and then it is added under
   `tools/wiremock/`.
3. `make e2e --only E2E-LLM-` runs 12 and reports 0 missing; the 45 s timeout case is bounded and does not hang.
4. `make local-gate PRESET=clang-22-libcxx-debug` → `GATE PASSED`.
5. One commit: `test(e2e): cover the model reply`, deleting this task file.

## Files

1. `app/tests/e2e/llm_graph_test.cpp`.
2. `scripts/e2e/process/llm_reply.py`; `tools/wiremock/` only if a mapping is genuinely missing.
3. `docs/e2e/llm-reply.md` only if a case is found wrong.

## Dependencies

- After 096b and 096d.

## Out of scope

- A live model or a live chat — `drive=telegram-live` stays manual.
