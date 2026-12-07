# 021 — Community files: SECURITY.md, issue forms, CODEOWNERS

**Status: decided, not implemented.**

## Why

The repository has a PR template and nothing else under `.github/` for the people who arrive without one. Three
files are standard for any public project, and for this one the first is not optional: the bot holds a TDLib
session, `api_hash`, a 2FA password, a proxy secret and QR login links (the secrets `AGENTS.md § Non-negotiable
rules` — Logging — forbids logging), and a contributor's first instinct on a bug is to paste `config.json` and
the log. A security policy and a bug form with a "secrets removed" field are what stand between that and a
leaked Telegram account.

None of the three contains a fact that can go stale: they are addresses, forms and a file glob.

## Acceptance Criteria

1. `SECURITY.md` at the root (GitHub surfaces it under the *Security* tab). Contents, in this order:
   - **Supported versions**: the latest release tag only (`main` is development, not a release).
   - **Reporting**: GitHub private vulnerability reporting (Settings → Code security → enable; the task enables
     it in the same change and names the link), with "do not open a public issue" stated once. No email address
     is invented — if private reporting is the channel, the file says so and stops there.
   - **What counts**: anything that leaks a secret listed above, lets a non-contact reach the brain (a
     `RULE-ACCESS-*` bypass), or lets a reply leave the husband/contact boundary (`RULE-CONTENT-*`). Links to
     `docs/DOMAIN_RULES.md` rather than restating the rules.
   - **Safe harbour** one line for researchers acting in good faith.
2. `.github/ISSUE_TEMPLATE/bug_report.yml`: fields — summary, **config.json with `api_hash`, `phone`,
   `tdlib_db_key`, proxy secret and any code or QR link removed** (the form's own description text says what to
   remove), the log excerpt with the same warning, `smlq_sfw --version` output, steps, expected. Validation
   (`required: true`) on summary, version and steps; the two secret-bearing fields are *not* required, so nobody
   pastes a secret to satisfy a form.
3. `.github/ISSUE_TEMPLATE/feature_request.yml`: problem, proposed behaviour, **which roadmap phase it belongs
   to** (a dropdown of `Beta 1 … Release` + "none — a new phase"), with the description stating that features
   land as `todo/mvp_<phase>.md` plans, not as issues, and the issue is closed once the plan names it.
4. `.github/ISSUE_TEMPLATE/config.yml`: `blank_issues_enabled: false`; contact links — Security → `SECURITY.md`,
   Questions → `docs/CONTRIBUTING.md § Questions`.
5. `.github/CODEOWNERS`: `* @ai-warevo` — one line, the owner's GitHub account verified with `git log
   --format='%ae' | sort -u` before writing it.
6. `README.md § Documentation` gains `[Security](SECURITY.md) — what is a vulnerability here and how to report
   one` after *Contributing*. `docs/CONTRIBUTING.md § Questions` gains one sentence: a vulnerability goes to
   `SECURITY.md`, never to an issue.
7. The forms are validated by rendering: GitHub's issue-form schema is strict and has no local validator in this
   repository's toolset (PyYAML is not a dependency), so the task pushes the branch, opens *New issue* on it,
   and records in the commit body that each form rendered with its fields and `required` marks. The three YAML
   files are otherwise 2-space, `name:`/`description:` on every field — the schema GitHub documents.
   `make local-gate PRESET=clang-22-libcxx-debug` → `GATE PASSED` (docs-only; nothing in the gate reads
   `.github/`).

## Files

1. `SECURITY.md`, `.github/CODEOWNERS`, `.github/ISSUE_TEMPLATE/{bug_report.yml,feature_request.yml,config.yml}`.
2. `README.md`, `docs/CONTRIBUTING.md` — the pointers.
3. One commit: `chore(community): SECURITY.md, issue forms with a secrets warning, CODEOWNERS`, deleting this
   task file.

## Out of scope

Discussions (a setting, and the project has no user base yet); a `SUPPORT.md` (CONTRIBUTING § Questions is it);
a threat model — the security-relevant rules are already cataloged by `RULE-*` ID.
