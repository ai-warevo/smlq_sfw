# 096c — e2e: the turn graph, the scripted model and deterministic time

**Status: planned.**

## Why

Access, rate, filter and memory cases need the real `TurnIntake` → `Orchestrator` → `TurnPipeline` → `MemoryWriter`
path, and turn-flow/memory cases need the presence pause, the wall clock and the sleeper to be deterministic. The
production assembly hardcodes all three.

## Acceptance Criteria

1. `brain::OrchestratorDeps` carries the delay policy, the sleeper, the steady and wall clocks and the quiet-hours
   calendar as defaulted fields; `create_orchestrator` takes it as a trailing defaulted parameter. Production callers
   pass nothing and their behavior is unchanged; the brain unit tests stay green.
2. The e2e support library gains `E2eGraph`: the real `InProcessBus`, `SqliteMemoryStore`, deferred store, tool
   executor, turn-trace writer, `TurnIntake`, `MemoryWriter` and `Orchestrator` over a scripted `ILLMClient` and
   `ITranscriber`; start/stop mirror `run_configured`'s order.
3. The scripted model records every `GenerateRequest` (messages, `response_schema`, `tools`), answers replies, facts,
   mood and embeddings from a script, and can hold a generation for lane-order cases.
4. `app/tests/e2e/turn_test.cpp` implements `E2E-BRAIN-02`; `make e2e --only E2E-BRAIN-02` passes with zero real
   sleeps and asserts the reply, `llm_requests_total{status="ok"}`, the journal row and the batch order.
5. `make test PRESET=gcc-15-debug`, `make asan`, `make tsan` and `make local-gate PRESET=clang-22-libcxx-debug` pass
   (production header changed).
6. One commit: `feat(e2e): add the deterministic turn graph`, deleting this task file.

## Files

1. `lib/domains/brain/include/brain/orchestrator.hpp`, `lib/domains/brain/src/orchestrator/orchestrator.cpp`.
2. `app/tests/e2e/graph_rig.{hpp,cpp}`, `scripted_llm.{hpp,cpp}`, `scripted_transcriber.{hpp,cpp}`,
   `turn_test.cpp`, `app/CMakeLists.txt`.
3. `docs/E2E_SCENARIOS.md` only if a case's Setup needs the new seam named.

## Dependencies

- After 096b.

## Out of scope

- Proactive/deferred producers — task 096h starts them from this rig.
- The process binary — task 096d.
