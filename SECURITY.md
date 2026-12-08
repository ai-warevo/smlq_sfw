# Security policy

## Supported versions

Only the latest release tag is supported — see
[Releases](https://github.com/ai-warevo/smlq_sfw/releases/latest). `main` is development, not a release.

## Reporting a vulnerability

Use GitHub private vulnerability reporting:
[Report a vulnerability](https://github.com/ai-warevo/smlq_sfw/security/advisories/new).
Do not open a public issue.

## What counts as a vulnerability

- **A secret leaks.** The TDLib session, `api_hash`, the 2FA password, the `phone` number, `tdlib_db_key`, the
  proxy secret and its credentials, or a QR login link appears in a log line, an error, a metric, an API answer
  or a reply. The logging rule that forbids it: [`AGENTS.md` § Non-negotiable rules](AGENTS.md#non-negotiable-rules).
- **A non-contact reaches the brain.** The bot answers, reads or reacts for someone who is neither the husband nor
  a contact — a `RULE-ACCESS-*` bypass.
- **A reply leaves the husband/contact boundary.** Content is sent or refused outside what the filter allows — a
  `RULE-CONTENT-*` violation.

The binding rules are cataloged by `RULE-*` ID in [Domain rules](docs/DOMAIN_RULES.md).

## Safe harbour

We will not pursue or support legal action against you for good-faith research, provided you test against your own
instance, do not access other people's data, and report what you find privately.
