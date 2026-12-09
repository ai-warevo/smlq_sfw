# 101 — brain: a reply is cut into natural chat messages

**Status: decided, not implemented.**

## Why

A streamed reply arrives as several chat messages, and where the cut falls decides whether it reads like a person or
like a token limit. [MVP Live replies](mvp_live_replies.md) § Chunking and delivery puts the cut in one pure planner:
sentence and paragraph boundaries first, a bounded ceiling second, never mid-word.

## Acceptance Criteria

1. `brain/src/handlers/reply_chunks.{hpp,cpp}` exposes one pure function that splits a reply into ordered chunks at
   sentence terminators (`.`, `!`, `?`, `…`) followed by whitespace or the end, and at paragraph breaks, never
   mid-word; each chunk keeps the terminator it ends on, and the separator whitespace at a cut belongs to neither
   chunk. The files are declared in `lib/domains/brain/CMakeLists.txt` with their test.
2. At most 1,000 characters per chunk; a single sentence longer than the ceiling is cut at its last whitespace before
   it, and a run with no whitespace is cut at the ceiling as the last resort — no chunk is empty.
3. `lib/domains/brain/tests/test_reply_chunks.cpp` pins: a sentence boundary, a paragraph break, the 1,000-character
   ceiling, a long sentence cut at a word, a text with no terminal punctuation, an empty or whitespace-only input
   producing no chunk, and that joining the chunks reproduces the text apart from the separator whitespace.
4. No channel or core change: the pieces travel over the existing `SendMessageCommand`, and each is far below
   Telegram's 4,096-unit split, so the channel's splitter stays the fallback rather than the path.
5. `make test PRESET=gcc-15-debug` passes; `make asan && make tsan` passes.
6. `make local-gate PRESET=clang-22-libcxx-debug` → `GATE PASSED`.
7. One commit: `feat(brain): a reply is cut into natural chat messages`, deleting this task file.

## Files

1. `lib/domains/brain/src/handlers/reply_chunks.{hpp,cpp}`, `lib/domains/brain/CMakeLists.txt`.
2. `lib/domains/brain/tests/test_reply_chunks.cpp`.

## Dependencies

- After 100.

## Out of scope

- The pacing, the typing indicators and the delivery loop — task 102.
- The reply style (typos): the handler renders each chunk before publishing, and the planner only cuts plain text.
