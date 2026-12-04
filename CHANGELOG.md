# Changelog

All notable changes to this project will be documented in this file.

The format is based on [Keep a Changelog](https://keepachangelog.com),
and this project adheres to [Semantic Versioning](https://semver.org).

## [Unreleased]

### Added

- `--version` / `-v` and `--help` / `-h`: print the version and configure-time build metadata (build type, compiler, OS/arch) or the usage, and exit `0` without touching `config.json` or the logger.
- CI starts the installed binary in every preset: the CTest case `smlq_sfw_version_smoke`, `make smoke` after `make test`, and `smlq_sfw --version` in `Dockerfile.prod`.
- Health state and Prometheus metrics (`/health`, `/metrics` on `metrics_bind`); Compose and `Dockerfile.prod` health checks fail while the channel is not authorized.
- `telegram.proxy`: connect through an MTProto or SOCKS5 proxy given as a Telegram share link (`tg://proxy?…`, `tg://socks?…`, or the same under `https://t.me/`). The link is the single source of truth: with none, the channel disables the proxy TDLib remembered from an earlier start.

## [0.0.9] - 2026-12-03

### Changed

- Maintenance release

## [0.0.8] - 2026-12-02

### Changed

- Maintenance release