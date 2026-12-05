# Release 0.1.0 — MVP 1 Echo Bot

> **Status**: Released
> **Release date**: 2026-12-05
> **Phase**: Alpha 1
> **Spec**: [mvp_alpha1.md](mvp_alpha1.md)

## Summary

The first 0.1.0 release delivers an end-to-end Telegram echo bot. It authenticates through TDLib, accepts permitted private text messages, simulates typing, and replies with the same text. It also adds production-facing configuration, health reporting, connection recovery, proxy support, and command-line build identification.

## Included

### Telegram and echo flow

- TDLib authorization supports QR login, phone code, and 2FA; rejected codes and passwords can be retried, and the session is persisted in the configured TDLib directory.
- A dedicated receive thread handles TDLib updates. Authorization prompts run separately, and start/stop follow a single-shot lifecycle.
- Private messages are filtered by the owner/contact allowlist. Outgoing messages, service messages, non-text content, startup backlog, and duplicates are ignored.
- The Brain echoes non-empty text through typed bus events, preserving trace, chat, and reply-to identifiers. Typing status and bounded asynchronous delays are included.
- Per-sender and global inbound limits, per-chat message limits, and a shared outbound limit protect Telegram operations. TDLib flood waits pause outbound requests.
- Optional MTProto and SOCKS5 proxy share links configure Telegram connectivity.

### Configuration and operation

- All settings, including credentials, are loaded from `config.json`; invalid or missing required values fail at startup. `SMLQ_CONFIG_PATH` and `--config` select an alternate file.
- `--version` and `--help` work without loading configuration. Version output includes build type, compiler, and platform metadata.
- Distinct exit codes report configuration, startup, and Telegram channel failures.
- `/health` and `/metrics` report authorization, connectivity, uptime, message counters, and processing latency. Container health checks require both authorization and a ready Telegram connection.
- Telegram connection attempts tolerate brief outages and fail with an operator-facing error when the configured retry budget expires.

### Platform and build

- OS-specific operations are isolated in the platform library, with Windows build support alongside POSIX.
- The CI pipeline builds, tests, lints, and starts the installed executable as a smoke check.

## Configuration reference

Settings live in `config.json`; see [README.md](../README.md#configuration) for the full key list, defaults, validation rules, and proxy setup. Copy `config.json.example`, fill in the Telegram credentials and owner ID, then build and run with the repository's Make targets.

## Architecture

```mermaid
graph TB
    subgraph App[smlq_sfw single process]
        Bus[aw::tobus::InProcessBus]
        TG[Telegram Channel / TDLib]
        Brain[Brain / Echo]
        TG -->|MessageReceivedEvent| Bus
        Bus -->|subscribes| Brain
        Brain -->|SendMessageCommand| Bus
        Bus -->|dispatch| TG
    end
```

Channel and Brain communicate through shared typed events on the event bus. Brain has no direct TDLib dependency; the channel owns Telegram operations and its dedicated receive thread.

## Verification

The release pipeline runs formatting, builds, tests, lint, installed-binary smoke checks, and Windows compilation. See the repository CI workflow for the current matrix and results.
