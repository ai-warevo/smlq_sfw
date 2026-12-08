# 020 — README says what is built; the PR template names a target that exists

**Status: decided, not implemented.**

## Why

Two statements on the repository's front door are not true today.

**The README promises five features that do not exist.** `§ What it does` lists six bullets; one is built
(*Communicates like a human*), and five are not: photos ("ComfyUI, future" — in prose, without the tag), then
memory, initiative, public-content analysis and voice, each tagged `(future)`. That is the first text a visitor
reads, and it reads as an AI-character pitch, not as a C++23 Telegram bot that logs in, filters, and answers. What is
built — Alpha 1 and 2: QR / phone / 2FA login, the husband + contacts filter, typing and the natural delay,
LLM replies through llama.cpp with the JSON reply contract, the ordered shutdown, `/health` + `/metrics`, 234
tests at 88 % line coverage — is in `ROADMAP.md` and `ARCHITECTURE.md`, not on the front door. A roadmap is the
honest place for what is next; a feature list is the honest place for what is.

**The PR template asks for `make gate`.** `.github/PULL_REQUEST_TEMPLATE.md:26` has
`` `make gate PRESET=<preset>` ``; the target is `local-gate` (`mk/local.mk:39`), and no `gate` target exists.
A contributor filling the checklist in good faith either ticks a command that does not run or hunts for it.

## Acceptance Criteria

1. `README.md § What it does` is rewritten as two parts:
   - **Built** — one bullet per delivered capability, each a fact a reader can verify from the docs: Telegram
     login by QR, phone code or 2FA; answers only the husband and Telegram contacts (default deny, every rule
     by `RULE-*` ID in `docs/DOMAIN_RULES.md`); replies from a local model through llama.cpp with typing
     simulation and a natural pause; `/health` and `/metrics` for Prometheus; one binary, one `config.json`,
     a read-only release image. No number that is not test-pinned or generated (coverage and test counts are
     **not** written into the README — they live in the badge and in CI).
   - **Next** — one sentence linking to `[Roadmap](docs/ROADMAP.md#planned-phases)`: "Memory, initiative, voice,
     photos and public-content analysis are planned, one phase plan each — the roadmap is the source." The five
     unbuilt bullets are deleted, not re-tagged.
2. The `## Architecture` mermaid graph stays; the paragraph under it ("Four bounded contexts … The scaling path
   can split them …") stays as is — it is scope 017's, not this task's. This task touches only `§ What it does`.
3. `.github/PULL_REQUEST_TEMPLATE.md:26` reads `` `make local-gate PRESET=<preset>` `` — the gate's real name and
   the form `AGENTS.md § Task loop` uses. Every other `make <target>` named in the template is checked against
   the `target:` lines of `Makefile` and `mk/*.mk`, and the commit body states that each resolves
   (`make test PRESET=gcc-15-debug`, `make asan`, `make tsan` do).
4. `grep -n '(future)' README.md` and `grep -n 'ComfyUI, future' README.md` both print nothing;
   `grep -rn 'make gate ' --include=*.md .` prints nothing.
5. `docs-check` (task 016, if landed) or the one-off link probe reports every README link resolves.
   `make local-gate PRESET=clang-22-libcxx-debug` → `GATE PASSED`.

## Files

1. `README.md` — `§ What it does` only.
2. `.github/PULL_REQUEST_TEMPLATE.md` — line 26.
3. One commit: `docs: README says what is built, and the PR template names the gate that exists`, deleting this
   task file.

## Out of scope

`§ Quick Start`, `§ Architecture` and the release-image block — task 017. `ROADMAP.md` content — unchanged; it is
linked, not restated.
