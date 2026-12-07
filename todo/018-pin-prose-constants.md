# 018 — the prose constants are pinned: a test cites the paragraph that states them

**Status: decided, not implemented.**

## Why

`ARCHITECTURE.md` states numbers the code decides: "a 2 s connect and a 45 s total deadline per attempt, and at
most two retries — after 250 ms, then 1 s", "`max_tokens 1024`", "the last 128 (chat, message) pairs for ten
minutes", "Telegram's 4096-character limit", "the 1,024 bound". Each lives as a constant in code
(`LlamaClientOptions`, `kSeenTtl`/`kMaxSeenMessages`, `kMaxMessageTextLength`, `kMaxPendingRequests`) and again
as a sentence in prose, and nothing compares the two. The code comment on `retry_delays` already cites the
paragraph ("docs/ARCHITECTURE.md § Event Flow") — the relation exists, only the compiler cannot see it.

The repository already has the mechanism: `config_test.cpp` pins every `config.json` default "against the
literals the documentation states rather than against `Config{}`", so a default cannot change without the doc
changing in the same commit. This task extends that pin from `config.json` defaults to the compiled-in constants
the prose states.

One drift found while writing this task, to fix in the same change: `lib/core/include/core/config.hpp:49` has
`int connect_timeout_sec = 60;` — that is the **TDLib** connect timeout, not the LLM's 2 s; the prose is right,
but a reader of `config.hpp` next to `LlamaClientOptions::connect_timeout{2000}` cannot tell. The comment on the
field says which one it is.

## Acceptance Criteria

1. `lib/infra/llm/tests/llm_test.cpp` gains one case, `llm: the documented deadlines and retries are the
   defaults`, asserting `LlamaClientOptions{}` against the literals `ARCHITECTURE.md § Event Flow` states:
   `connect_timeout == 2'000ms`, `total_timeout == 45'000ms`, `retry_delays == {250ms, 1'000ms}`,
   `max_tokens == 1024`. The case's comment quotes the sentence and names the section, so the failure message
   tells the editor which paragraph to edit.
2. `lib/domains/channel_tg/tests/test_roster.cpp` (the dedup half) gains
   `channel_tg: the dedup cache's documented bound and TTL` — `SeenMessages::kMaxSeenMessages == 128`,
   `kSeenTtl == 10min` — with the comment citing `ARCHITECTURE.md § Event Flow`'s dedup sentence and
   `RULE-CHAT-10`.
3. `lib/domains/channel_tg/tests/test_request_tracker.cpp` gains the same shape for
   `RequestTracker::kMaxPendingRequests == 1024`, and `test_outbound.cpp` for
   `kMaxMessageTextLength == 4096` (Telegram's published limit — the comment says it is Telegram's constant, not
   ours, so the test is a change alarm, not a tuning knob).
4. Each new case is one `TEST_CASE` with a comment block of the form
   `/* Pins the number docs/ARCHITECTURE.md § <Section> states: "<sentence>". Change both, in one commit. */` —
   the same form `config_test.cpp` uses. No shared fixture, no helper: four `TEST_CASE`s, each a `STATIC_REQUIRE`
   or a `REQUIRE` on a literal.
5. Every number the prose states is either pinned by criterion 1–4 or **is removed from the prose**: grep
   `docs/ARCHITECTURE.md` for `[0-9]+ ?(ms|s\b|minutes|tokens|characters)` and for `\b(1,?024|128|4096|8,?192)\b`;
   each hit is either in a pinned sentence or is a `config.json` default (already pinned by `config_test`) — any
   other is a sentence stating a constant with no pin, and the task ends only when the list is empty. The
   8,192-token server context is a llama-server launch flag in `docker/compose.yml`, not a C++ constant: it is
   pinned by `scripts/compose.py`'s render check if one exists, otherwise it stays prose and is listed in the
   commit body as the one unpinned number, with the reason.
6. The `config.hpp:49` field gets its one-line `/* */` comment: *TDLib's connect timeout in seconds; the LLM's
   2 s connect is `LlamaClientOptions::connect_timeout`*. `make rules-check` stays green (no `RULE-*` text
   changes).
7. `docs/CODING_CONVENTIONS.md § Testing` gains one bullet: **A number in prose is a pinned number** — a doc
   sentence that states a compiled-in constant has a test asserting that constant and citing the sentence;
   `config_test` is the pattern. `AGENTS.md § Testing` gains the one-line router form.
8. `make local-gate PRESET=clang-22-libcxx-debug` → `GATE PASSED`;
   `make local-quick DOMAIN=llm PRESET=clang-22-libcxx-debug` and `DOMAIN=channel_tg` run the new cases.

## Files

1. `lib/infra/llm/tests/llm_test.cpp`, `lib/domains/channel_tg/tests/test_roster.cpp`,
   `test_request_tracker.cpp`, `test_outbound.cpp` — the four cases.
2. `lib/core/include/core/config.hpp` — the `connect_timeout_sec` comment.
3. `docs/CODING_CONVENTIONS.md`, `AGENTS.md` — the rule (criterion 7).
4. One commit: `test: pin the constants the architecture doc states — deadlines, retries, the dedup cache, the
   4096 split, the request bound`, deleting this task file.

## Out of scope

Pinning numbers in `DOCKER.md` / `DEPLOYMENT.md` (Compose facts, covered by `ci-docker-check`'s render where they
are structural); the 8,192 server context (criterion 5's carve-out); `ROADMAP.md` (plans, not facts).
