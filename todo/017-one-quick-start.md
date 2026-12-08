# 017 — one Quick Start: README links, the docs own the commands

**Status: decided, not implemented.**

## Why

The from-source command block exists three times: `README.md § Quick Start` (4 commands), `docs/LOCAL.md § From
source, on the host` (7 commands, the complete one with `ext-deps` and `cp config.json.example`), and
`docs/DEVELOPMENT.md § Build loop` (the same 6 as a bare list). The release-image block exists twice (README and
`DEPLOYMENT.md`). They already differ: README omits `ext-deps` and the `cp`, so a reader who follows only the
README on a fresh clone gets a configure error. A command sequence is a fact with one home; the index page links
to it.

The same applies to `README.md § Architecture`: the context table and the "scaling path" sentence restate
`ARCHITECTURE.md` and `ROADMAP.md` in shorter, driftier form.

## Acceptance Criteria

1. `README.md § Quick Start` keeps exactly the `config.json` sentence and one block — the **seven** commands of
   `LOCAL.md` (`cp` … `local-run`), verbatim with their comments — and ends with one link:
   "Every other way to run — the release image, the development container, the WireMock double:
   `[Deployment](docs/DEPLOYMENT.md#ways-to-run)`." The release-image block is removed from README (it stays in
   `DEPLOYMENT.md § Ways to run`).
2. `docs/LOCAL.md` is the one source of the from-source block; `docs/DEVELOPMENT.md § Build loop` drops its
   bare six-line list and opens with "The commands, in order, with what each needs: `[LOCAL § From source, on the
   host](LOCAL.md#from-source-on-the-host)`" followed by what the section uniquely owns — the stamp behaviour of
   `deps`, the smoke path, the Python helpers.
3. `README.md § Architecture` shrinks to the Mermaid graph (it is the project's front picture) plus one link to
   `[Architecture](docs/ARCHITECTURE.md)`; the four-context table and the scaling-path sentence are deleted —
   the table restates `AGENTS.md`'s layer table, the sentence restates `ROADMAP.md`.
4. `README.md § What it does` keeps its `(future)` tags but each one becomes a link to the phase that delivers
   it (`docs/ROADMAP.md#planned-phases`): photo → RC 1, remembers → Beta 1, takes initiative → Beta 2, analyzes
   public content → RC 1, voice → RC 1. The roadmap is the one place a phase's content is described.
5. No sentence is lost that states a fact the remaining docs do not: before deleting, grep each removed line's
   distinctive phrase (`restart always`, `read-only`, `beside the CPU model server`) across `docs/`; a phrase
   that lives only in README moves into `DEPLOYMENT.md § Ways to run`, not out of the tree.
6. `docs-check` (task 016, or the one-off script body if 016 is not yet landed) reports every link resolves;
   `make local-gate PRESET=clang-22-libcxx-debug` → `GATE PASSED`.

## Files

1. `README.md` — § What it does, § Architecture, § Quick Start.
2. `docs/LOCAL.md`, `docs/DEVELOPMENT.md` — the two owners.
3. `docs/DEPLOYMENT.md` — receives any fact that was README-only (criterion 5).
4. One commit: `docs: one Quick Start — README links, LOCAL.md owns the commands`, deleting this task file.

## Out of scope

`AGENTS.md` (task 019); the Documentation index in README (task 016's check guards it).
