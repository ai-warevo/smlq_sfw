# 036 — Compose service graph: hard dependency on an optional LLM service, conflicting profiles

- **Priority:** Medium
- **Category:** Deployment

> Derived from reading the Compose files and the Compose merge rules; verify with `docker compose config`.

## Affected files & line numbers

- `compose.yml:34-36` — `smlq_sfw` requires `llama-server` to be `service_healthy`.
- `compose.yml:45-49` — `llama-server` is in profile `cpu` and its command has no `--model`.
- `compose.dev.yml:21-23,27-29` — repeats the dependency; adds `--model` for the dev override only.
- `compose.prod.yml:14-17` — sets `profiles: ["gpu"]` and a CUDA image on the same service name; sequence values are appended on merge, so the service ends up in both profiles with the CUDA image.
- `compose.prod.yml:3-4`, `compose.yml:26,46,61,74` — images referenced by `latest` / `server` tags.
- `compose.yml:60-82` — `comfyui` and `tts` start unconditionally although no code calls them.

## Problem

- The application depends on a service that is disabled unless a profile is selected, so a plain `docker compose up` cannot resolve the graph.
- The current binary (Alpha 1 echo) performs no HTTP call; it nevertheless cannot start until a multi-gigabyte model server reports healthy.
- `docs/mvp_infra.md:80` requires the CPU and GPU variants to be mutually exclusive; the merge makes one service belong to both.
- Mutable tags contradict decision 35 ("pinned image/model/dependency versions").

## Risk

The documented deployment path fails or pulls unintended images; the bot's availability is coupled to services it does not use.

## Acceptance Criteria

- [ ] `docker compose -f compose.yml config` and the dev and prod combinations succeed with no profile and with each profile.
- [ ] `smlq_sfw` starts without `llama-server` until code depends on it (`depends_on … required: false`, or the dependency is added with Alpha 2).
- [ ] CPU and GPU LLM variants are separate services or exclusive profiles; the base `llama-server` command includes the model path.
- [ ] Every image is referenced by version tag or digest.
- [ ] `comfyui` and `tts` are behind profiles until used.
