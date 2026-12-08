# 035 — infra: the model transport and the metrics server survive a hostile peer

**Status: decided, not implemented.**

## Why

The LLM response is the only network payload the process parses, and the write callback appends it without a ceiling while transparent decompression is enabled: a broken, compromised or MITM endpoint can expand a small compressed body into an unbounded allocation, and the eventual `bad_alloc` is thrown out of a libcurl C callback (undefined, in practice terminate). The same transport leaves libcurl's proxy options unset, so `http_proxy`/`ALL_PROXY` in the environment silently route the husband's messages through a third party — contrary to "SMLQ_CONFIG_PATH is the only env input". The response validator narrows server-supplied token counts with an unchecked `get<int32_t>()` (the validator must not throw), `HttpWorker::push` accepts a job after the last worker decided to stop (that coroutine suspends forever), and the Prometheus exposer keeps its two default workers with no request timeout, so two slow connections darken `/health`.

## Acceptance Criteria

1. The response body is capped at 1 MiB inside the write callback (post-decompression) and returning 0 makes libcurl fail with `CURLE_WRITE_ERROR`, reported as `llm_unavailable`; the cap lives in a small pure helper with a unit test for "under", "at" and "over" the limit.
2. `CURLOPT_PROXY ""` and `CURLOPT_NOPROXY "*"` are set with a comment saying why; no ambient proxy can route a completion.
3. Token counts are range-checked or clamped (or stored as `int64_t`) after a type check, and `validate_completion` cannot throw for any JSON envelope; a scripted response with an oversized `usage` still yields the reply, with clamped counts.
4. `HttpWorker` gains an idempotent `stop()`, and `push` after it reports an error (the awaiter surfaces it) instead of queuing into a dead queue; a test drives `run()` after `stop()` and asserts the error.
5. The Prometheus exposer is built with explicit `num_threads` (at least 4) and `request_timeout_ms` (5000), and `docs/CONFIGURATION.md`/`docs/DEPLOYMENT.md` state that a non-loopback `metrics_bind` is an unauthenticated endpoint.
6. `curl_easy_setopt` results are checked; the first failure fails the request with its `llm_unavailable` log.
7. `make local-gate PRESET=clang-22-libcxx-debug` → `GATE PASSED`; `make test PRESET=gcc-15-debug` (CMake, telemetry and llm); `make asan && make tsan` (worker threads).
8. One commit: `fix(infra): the model transport and the metrics server survive a hostile peer`, deleting this task file.

## Files

1. `lib/infra/llm/src/http_transport.cpp`, `lib/infra/llm/include/llm/http_worker.hpp`, `lib/infra/llm/src/response_validator.cpp`, `lib/infra/llm/tests/llm_test.cpp`.
2. `lib/infra/telemetry/src/metrics.cpp`, `lib/infra/telemetry/tests/metrics_http_test.cpp` if the options need a case.
3. `docs/CONFIGURATION.md`, `docs/DEPLOYMENT.md`.

## Out of scope

TLS pinning and a proxy setting in config.json (the direct connection is the contract); streaming responses; replacing the prometheus exposer.
