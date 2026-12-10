# 133 — brain: one turn pipeline serves the reply path

**Status: decided, not implemented.**

## Why

The reply path is already the character's turn — typing, pause, context, prompt, generation, style, publish, fact
tail — but it lives inside `LlmHandler::handle_batch`, and [MVP Initiative](mvp_initiative.md) needs the same path for
a proactive intent while [MVP Tools](mvp_tools.md) and [MVP Live replies](mvp_live_replies.md) each add a stage.
Extracting it once, before 089/090, is what keeps those phases from copying it.

## Acceptance Criteria

1. `brain::TurnPipeline` (declared in `brain/include/brain/turn_pipeline.hpp`, implemented under `brain/src/turn/`)
   owns the stages of `LlmHandler::handle_batch` unchanged: the typing indicator and presence pause, the stored
   window, the recall query and search, the facts and the approved profile, the bounded prompt,
   `ILLMClient::generate`, the reply style, the publish and the fact-extraction tail.
2. `TurnInput{trace_id, chat_id, sequence, trigger, std::vector<core::channel::IncomingMessage> current}` and the
   pipeline's result type are declared; `TurnTrigger` is a Brain type here and moves to `core/events/turn.hpp` with
   task 134.
3. `brain/src/turn/` is a new ladder area inserted between `prompt/` and `handlers/` in
   `lib/domains/brain/CMakeLists.txt`; `cmake/aw_smlq_sfw__check_src_ladder.cmake` accepts the order and `handlers/`
   may include `turn/`.
4. `LlmHandler` becomes a thin `Handler<core::channel::MessageReceivedEvent>` that builds a `TurnInput` and calls the
   pipeline; `create_orchestrator` builds the pipeline once and injects it.
5. No behavior change: every existing `lib/domains/brain/tests/` case passes unchanged, and `llm_handler.cpp` drops
   below the 500-line limit. The retrieval tasks (123–126) that name `llm_handler.cpp` target `turn/turn_pipeline.cpp`
   when they land after this task; the pipeline holds the same code.
6. `docs/ARCHITECTURE.md` § Constructor Injection's "Handlers" paragraph names the pipeline as the stages' home; no
   metric, config key or event changes.
7. `make test PRESET=gcc-15-debug` passes; `make asan && make tsan` passes.
8. `make local-gate PRESET=clang-22-libcxx-debug` → `GATE PASSED`.
9. One commit: `refactor(brain): one turn pipeline serves the reply path`, deleting this task file.

## Files

1. `lib/domains/brain/include/brain/turn_pipeline.hpp`, `lib/domains/brain/src/turn/turn_pipeline.{hpp,cpp}`.
2. `lib/domains/brain/src/handlers/llm_handler.{hpp,cpp}`, `lib/domains/brain/src/orchestrator/orchestrator.cpp`,
   `lib/domains/brain/CMakeLists.txt`.
3. `lib/domains/brain/tests/` (the include and constructor changes the extraction forces).
4. `docs/ARCHITECTURE.md`.

## Dependencies

- After 088, before 089/090.

## Out of scope

- The trigger event and the inbound/proactive translation — task 134.
- The tool loop — task 091.
- The chunked send — tasks 101 and 102.
- The activity gate and deferral — tasks 135 and 136.
