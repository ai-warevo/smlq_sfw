# 131 — core,infra,build: the character spec is an identity core plus scene modules

**Status: decided, not implemented.**

## Why

Every image prompt needs the same identity facts — face, freckles, the beauty mark, the piercing sides, the mirroring
rule — and a scene-dependent set — body, hair style, wardrobe. Pasting the whole 4 KB file dilutes the prompt;
embedding ten tiny sections buys nothing. The spec already carries an `Index:` line per section (the roadmap commit
added it), so the assembler can take the `core` sections always and the `scene` sections the request touches.

## Acceptance Criteria

1. `tools/ComfyUI/character_spec.md` is the input and is not changed by this task: every `##` section carries one
   `* **Index:** core` or `* **Index:** scene · tags: …` line; the parser reads the headings and that line.
2. The file is embedded at build time: `lib/infra/character_spec/CMakeLists.txt` reads it at configure time into a
   generated header (a `configure_file` template holding the text as a raw string), so the deployed binary carries it;
   a missing file fails the configure and no runtime path or setting is added.
3. `lib/core/include/core/character/character_spec.hpp` declares `core::ICharacterSpec::assemble(scene)`; the
   implementation in `lib/infra/character_spec/character_spec.cpp` parses the embedded text into sections, validates
   that every section has a role and that every scene section has at least one tag, and answers `assemble(scene)` with
   the core sections plus the scene sections whose tags appear (lowercased substring) in the scene text, at most
   `kCharacterSpecTokens = 2,000` tokens by the module's byte estimate. Scene sections are dropped first and never
   core; when no tag matches, every scene section is included (fail-open); a spec the module cannot parse falls back
   to the whole text and one `Warn`. The query is injected, because the tool that consumes it lives in
   `domains/tools`, not in Brain.
4. `take_photo` (task 105) calls the injected `assemble(scene)` instead of reading the file, and its
   prompt-engineering request carries the assembled brief; the whole spec is never pasted into a generation again.
5. `lib/infra/character_spec/tests/` pins: the shipped spec parses and every section has a role; the core set is
   always present; a wardrobe scene excludes body and hair style; a no-match scene includes all scene sections; the
   2,000-token cap drops a scene section before any core one; a malformed `Index:` line is rejected.
6. `todo/mvp_photos.md` § Prompt and `todo/105-photos-tool.md` (criterion 1 and dependency) name the query; no rule,
   migration or metric.
7. `make test PRESET=gcc-15-debug` passes.
8. `make local-gate PRESET=clang-22-libcxx-debug` → `GATE PASSED`.
9. One commit: `feat(core,infra,build): the character spec is an identity core plus scene modules`, deleting this
   task file.

## Files

1. `lib/core/include/core/character/character_spec.hpp`.
2. `lib/infra/character_spec/` — `CMakeLists.txt` (the build-time embed), `src/character_spec.cpp`,
   `include/character_spec/character_spec.hpp`, `tests/`.
3. `todo/mvp_photos.md`, `todo/105-photos-tool.md`.

## Dependencies

- After 104, before 105 (which consumes it and closes the Photos phase).

## Out of scope

- Embedding the sections and ranking them by similarity: three scene modules do not need a vector.
- The archive of past successful prompts: explicit prompts are the husband's private record and the acceptance loop
  already retries drift; it needs a decided privacy and retention rule first.
- A per-character or per-chat spec: one character, one file in the tree.
