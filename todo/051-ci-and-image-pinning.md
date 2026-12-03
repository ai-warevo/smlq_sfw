# 051 — CI references mutable refs; workflows are inconsistent with each other

- **Priority:** Low
- **Category:** CI / Supply chain

> Reusable workflows live in another repository and were not inspected; items marked "verify" need confirmation there.

## Affected files & line numbers

- `.github/workflows/on_pr__main.yml:33,42`, `on_push__main_build_n_coverage.yml:31,47`, `on_wfd__release.yml:44,52,68,122` — reusable workflows referenced at `@main`.
- `.github/workflows/on_push__main_docker.yml:37,40,43,51,58`, `on_wfd__release.yml:81,84,90,93,101,109` — third-party actions pinned by major tag, not commit SHA; `setup-buildx-action` is `@v3` in one file and `@v4` in the other, `build-push-action` `@v6` and `@v5`.
- `.github/workflows/on_pr__main.yml:34-39` — no `docker_image_prefix` and no `setup_cmd`, unlike `on_push__main_build_n_coverage.yml:33,36`; verify that pull requests build in an image that contains the TDLib package (`Makefile:8` sets `--build=never`).
- `.github/workflows/on_pr__main.yml:7-18` — path filter excludes `docker/**`, `compose*.yml`, `docs/**`; if the jobs are required checks, such pull requests never get a status.
- `.github/workflows/on_push__main_build_n_coverage.yml:21-23` — `contents: write` for the whole workflow.
- `.github/workflows/on_wfd__release.yml:105,116-117` — every release moves `latest`; `provenance: false`, `sbom: false`.
- `docker/Dockerfile:4`, `docker/Dockerfile.prod:4` — `ubuntu:26.04` by tag; `docker/Dockerfile.ci.*:4` — base images by mutable tag.
- `docker/Dockerfile.prod:6` — `TZ=Asia/Krasnoyarsk` baked into the image.
- `docker/Dockerfile.prod:9-10,17` — runtime libraries are not installed explicitly; verify the release binary's dynamic dependencies (`ldd`) against the image.

## Problem

The pipeline that builds and publishes the binary executes code from branches and tags that can change without a commit in this repository, and the PR and main workflows are configured differently, so a green pull request does not predict a green main build.

## Risk

A compromised or changed upstream ref alters release artifacts; CI results are not reproducible.

## Acceptance Criteria

- [ ] Reusable workflows and third-party actions are pinned to commit SHAs (with a version comment); action versions are the same in all workflows.
- [ ] PR and main workflows pass the same image prefix and set-up command.
- [ ] Workflow permissions are least-privilege per job.
- [ ] Base images are pinned by digest; the production image takes `TZ` from the environment only.
- [ ] The release job runs the built image once (`--version`, task 048) before pushing, proving its runtime dependencies are present.
- [ ] Release images carry provenance and an SBOM, or the decision not to is documented.
