# 046 — Placeholder libraries, empty interfaces, and commented-out declarations

- **Priority:** Low
- **Category:** Maintainability / YAGNI

## Affected files & line numbers

- `lib/net/src/stub.cpp:1`, `lib/storage/src/stub.cpp:1`, `lib/llm/src/stub.cpp:1` — empty translation units that exist to make static libraries.
- `lib/net/include/net/http_client.hpp:24-28` — empty `HttpClient` with a commented-out method.
- `lib/core/include/core/llm/illm_client.hpp:26-48` — three interfaces with only a virtual destructor and commented-out methods.
- `lib/core/include/core/storage/imemory_store.hpp:28-36` — same.
- `lib/llm/include/llm/llama_client.hpp:9-12`, `comfy_client.hpp:9-12`, `tts_client.hpp:9-12`, `lib/storage/include/storage/sqlite_memory_store.hpp:9-12` — empty derived classes.
- `lib/core/include/core/llm/illm_client.hpp:11-24`, `lib/core/include/core/storage/imemory_store.hpp:11-26`, `lib/net/include/net/http_client.hpp:12-22` — request/response structs with no user.
- `CMakeLists.txt:32,34,35` — the three placeholder domains are built and tested on every run.
- `AGENTS.md:140-141` — comments must explain "why"; commented-out code is not that.
- `docs/ARCHITECTURE.md:102` — says `net → telemetry + libcurl`; `lib/net/CMakeLists.txt:6-7` depends on `core` only.

## Problem

Three of seven domains contain no behaviour. Their interfaces are fixed in headers before any caller exists, their intended API lives in comments the compiler does not check, and their tests assert that a null pointer is null (task 031). The structs already disagree with the design document (`GenerateRequest` vs `GenerateReplyRequest`, `int` vs `std::uint32_t` token counts).

## Risk

Speculative contracts are treated as decided when the real feature arrives; build and review time is spent on code that does nothing.

## Acceptance Criteria

- [ ] Either the placeholder domains, empty classes, and unused structs are removed until the phase that implements them, or each interface has at least one real method, one implementation or fake, and one behavioural test.
- [ ] No header contains commented-out declarations; planned API is described in `docs/`.
- [ ] `docs/ARCHITECTURE.md` lists only domains that exist.
