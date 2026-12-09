# 082 — brain: replies carry the character's typos

**Status: decided, not implemented.**

## Why

A perfectly spelled assistant reads as a machine. [MVP Personality](mvp_personality.md) § Human typos adds a small,
deterministic imperfection on the way out: a 2 % adjacent-character swap and a 2 % keyboard-neighbour substitution.
It is output texture only — incoming text, identifiers and URLs are never touched — and one setting turns both off.

## Acceptance Criteria

1. A reply style unit (`reply_style.{hpp,cpp}` under `brain/src/character/`, the ladder area from task 080) applies,
   with an injected RNG, a 2 % adjacent-code-point swap and a 2 % keyboard-neighbour substitution (RU and EN
   layouts); the probabilities are compile-time constants, not settings.
2. The unit never edits a URL token, a path, an identifier-like run or an emoji sequence, and it works on Unicode
   code points, never bytes: a multi-byte character is swapped whole or left alone.
3. `LlmHandler` renders every outgoing reply through the unit before publishing `SendMessageCommand`, and the stored
   reply (`MessageSentEvent` → `MemoryWriter`) is the rendered text, so the history matches what was said.
4. `brain.typos_enabled` (true) disables both substitutions in one flag; the new `brain` config section arrives by the
   procedure in [CONFIGURATION § Adding a setting](../docs/CONFIGURATION.md) with its example, doc row and
   `config_test` default.
5. `lib/domains/brain/tests/test_reply_style.cpp` pins the probabilities with a scripted RNG, the URL and identifier
   exclusion, a multi-byte character, the RU and EN layouts, and the disabled path producing the input unchanged.
6. `docs/MEMORY.md` § Prompt records that the stored reply is the rendered text and
   [CONFIGURATION](../docs/CONFIGURATION.md) carries the setting.
7. `make test PRESET=gcc-15-debug` passes; `make asan && make tsan` passes.
8. `make local-gate PRESET=clang-22-libcxx-debug` → `GATE PASSED`.
9. One commit: `feat(brain): replies carry the character's typos`.
10. The same commit closes the phase: delete `todo/mvp_personality.md` and move its row in
    [ROADMAP](../docs/ROADMAP.md) from Planned to Delivered with the one-line summary.

## Files

1. `lib/domains/brain/src/character/reply_style.{hpp,cpp}`; the new source in `lib/domains/brain/CMakeLists.txt`.
2. `lib/domains/brain/src/handlers/llm_handler.{hpp,cpp}`.
3. `lib/core/include/core/config/brain.hpp`, `lib/core/src/config/brain.cpp`, `lib/core/include/core/config/config.hpp`,
   `lib/core/src/config/config.cpp`, `lib/core/src/config/sections.hpp`, `config.json.example`,
   `lib/core/tests/config_test.cpp`.
4. `lib/domains/brain/tests/test_reply_style.cpp`, `docs/CONFIGURATION.md`, `docs/MEMORY.md`, `docs/ROADMAP.md`,
   `todo/mvp_personality.md` (deleted).

## Dependencies

- After 081 (the `character/` ladder area exists).

## Out of scope

- Typos in the semantic section or in stored history: only the outgoing reply is rendered.
- Any stochastic model call: the RNG is injected, and a seed is not a setting.
