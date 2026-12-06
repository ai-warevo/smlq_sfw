# 074 — Bind the catalog and the file-size ceiling in AGENTS.md

## Context

The series 061–073 gives the repository its first binding rule catalog (`docs/DOMAIN_RULES.md`), rule-ID-tagged tests for every implemented rule, and a `channel_tg` whose production and test `.cpp` files are each at most 500 lines with one responsibility. Nothing in `AGENTS.md` says any of that has to stay true, so the next change can quietly undo it: a rule edited without its entry, a file grown back past the ceiling, a new rule without a tagged test.

## Scope

Governance text only, no source change:
- `AGENTS.md`: a new section **Domain rules** (binding catalog; a cataloged rule changes only in a task that names the rule ID and updates the entry and its tagged test in the same commit; a new rule arrives the same way, never as code first and a catalog line later).
- `AGENTS.md` § Testing: a 500 physical-line ceiling for every `.cpp` under `lib/` and `app/` — production and tests alike — with one cohesive responsibility per file; headers have no ceiling; an exception needs a backlog task with its rationale. The filter paragraph of `docs/ARCHITECTURE.md` § Event Flow (step 1) points at `RULE-CHAT-03/04` by ID.
- `docs/DEVELOPMENT.md` § Architecture rules: the same two rules in one sentence each, linking the catalog.
- The inventory re-measured and recorded in this task's commit message (or in the catalog's preface): which files are near the ceiling today.

## Acceptance Criteria

- [ ] `AGENTS.md` states that `docs/DOMAIN_RULES.md` is binding for business behaviour and that no cataloged rule may change without an explicit task naming the rule ID, with the catalog entry and its tagged test updated in the same commit.
- [ ] `AGENTS.md` sets a 500 physical-line ceiling for every `.cpp` under `lib/` and `app/` (production and tests), requires one cohesive responsibility per file, and says an exception requires a backlog task with its rationale; headers are excluded.
- [ ] `AGENTS.md` requires every implemented `RULE-*` entry to be covered by a Catch2 test tagged with the same ID, and new rules to update the catalog and tests in the same task.
- [ ] The governance text preserves every existing requirement: domain dependency direction, constructor injection, TDLib isolation and threading, secret handling, sanitizer checks.
- [ ] `docs/DEVELOPMENT.md` § Architecture rules names both rules and links the catalog.
- [ ] `make gate PRESET=clang-22-libcxx-debug` passes.

## Dependencies

- After 073 (the ceiling is stated once every file meets it).

## Deliverable

Two governance rules in `AGENTS.md` that keep the catalog and the file ceiling true after the series ends.
