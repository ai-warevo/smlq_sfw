# 019 — AGENTS.md is a router: one line per rule, the long form lives in docs/

**Status: decided, not implemented.**

## Why

`AGENTS.md` opens with "This file routes: it keeps the rules that are always in force and points at the document
that owns each topic in full" and closes with "Keep this file a router … write the rule into the `docs/` page
that owns the topic and add here one line that points at it". It does not do that for its two longest sections:
`§ Testing` (8 bullets, ~1,400 words) and `§ Comments` (7 bullets, ~600 words) each carry the full text of rules
that `docs/CODING_CONVENTIONS.md` carries again. Nine of the rules are present in both files, several word for
word (`Every test case asserts something production code did`, `Doxygen headers`, `No test hooks in production
classes`, `English only`, `Prefer block comments`, `No commented-out code`). Two copies of one rule is how a rule
changes in one place.

The non-negotiables already do it right — a bold name, the rule in one sentence, a `[§ link]` — and are what an
agent needs first. The two sections should take that form.

## Acceptance Criteria

1. `AGENTS.md § Testing` becomes a preamble line ("The rules every test follows; the full text of each is
   [CODING_CONVENTIONS § Testing](docs/CODING_CONVENTIONS.md#testing)") followed by one bullet per rule in the
   non-negotiables' form — **bold name, one sentence, link** — for: always test locally (the gate ends
   `GATE PASSED`); `.clang-tidy` enables every check and subtracts; no test hooks in production classes
   (`make_channel` + `FakeTdClient`); every case asserts something production code did; one file, one
   responsibility, ≤ 500 lines. Verified by grep: of these, only the **500-line ceiling** has no long form in
   `CODING_CONVENTIONS.md` today (`DEVELOPMENT.md § Architecture rules` states it; the full rule with its
   "blank lines and comments count" and "split along the responsibility, not compressed" clauses is in
   `AGENTS.md` alone) — that text **moves** into `CODING_CONVENTIONS.md § Testing` first, as a bullet, and the
   router line links to `#testing`. The other four are already there in full; their router lines link to the
   same heading.
2. `AGENTS.md § Comments` takes the same form for its seven rules: English only; explain why not what; prefer
   block comments; no commented-out code; a `NOLINT` names an enabled check and its reason; Doxygen headers
   (and, once 015 lands, the file-role rule — if 015 lands first, 019 keeps its line; if 019 lands first, 015
   adds it); `/** */` only for public API.
3. **The `## Testing` and `## Comments` headings stay** — `CODING_CONVENTIONS.md`, `DOMAIN_RULES.md`'s generator
   text and the 015–018 tasks link to `AGENTS.md#testing` / `#comments`. No heading in the file is renamed or
   removed; only the bodies shrink.
4. Every rule that is in `AGENTS.md` today is in exactly one of the two files in full and in the other as a
   router line: for each bold name in the two sections, `grep -c` of a distinctive phrase from the rule's full
   text is 1 in `docs/CODING_CONVENTIONS.md` and 0 in `AGENTS.md`, and the router line's link resolves
   (`docs-check`, task 016, proves the second half).
5. `AGENTS.md` drops below 120 lines (today: 146) with no rule lost: the commit body lists the nine rules that
   were duplicated and the `CODING_CONVENTIONS.md` heading each now lives under.
6. `make local-gate PRESET=clang-22-libcxx-debug` → `GATE PASSED` (`rules-check` regenerates
   `DOMAIN_RULES.md`, whose text cites `AGENTS.md § Testing` / `§ Comments` — the headings kept in criterion 3
   are what keep it current).

## Files

1. `docs/CODING_CONVENTIONS.md` — receives the three rules it lacks (criterion 1), in their owning sections.
2. `AGENTS.md` — the two section bodies.
3. One commit: `docs(agents): Testing and Comments become router lines — the long form lives in CODING_CONVENTIONS`,
   deleting this task file.

## Out of scope

The non-negotiables (already in router form); the `Start here` table; the task loop (it is the one thing an
agent cannot be pointed elsewhere to read).
