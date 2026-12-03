# 030 — First-party and TDLib dependencies are not pinned or locked

- **Priority:** Medium
- **Category:** Build reproducibility / Supply chain

## Affected files & line numbers

- `conan/conanfile.py:10-11` — `aw_tpl/[*]`, `aw_tobus/[*]` accept any version.
- `conan/conan.lock:3-8` — the lock lists `spdlog`, `nlohmann_json`, `fmt`, `catch2` only; `tdlib`, `aw_tpl`, `aw_tobus` are absent.
- `Makefile:75` — `--lockfile-partial` allows unlocked requirements.
- `Makefile:69-72` — `install` clones the default branch of `tpl` and `tobus` with no ref.
- `Makefile:59-61` — `create-deps` packages whatever is checked out in `../tpl` and `../tobus`.
- `Makefile:78-83` — `update-deps` pulls the default branch.
- `docker/Dockerfile.ci.*:18-19` — CI images bake in the state of those branches at image build time.
- `docs/mvp_infra.md:43` — "Do not use floating `main` for application dependencies in release builds."

## Problem

The two libraries that define the coroutine runtime and the event bus are taken from the tip of their default branches, and the resulting packages are not recorded in the lockfile. Two builds of the same commit of this repository can link different `tpl`/`tobus` code; a release cannot be rebuilt later; a breaking change upstream breaks every build at once.

## Risk

Non-reproducible releases, unbisectable regressions, and an unreviewed code path into the binary.

## Acceptance Criteria

- [ ] `conanfile.py` requires exact versions of `aw_tpl` and `aw_tobus`.
- [ ] `make install` checks out a pinned tag or commit of each sibling repository (refs stored in one tracked file).
- [ ] `conan.lock` contains every requirement including `tdlib`, `aw_tpl`, `aw_tobus`; `--lockfile-partial` is removed from `make deps`.
- [ ] A documented `make` target updates the pins and regenerates the lockfile in one step.
- [ ] CI fails when the lockfile is out of date with `conanfile.py`.
