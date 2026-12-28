/*
 @licstart  The following is the entire license notice for the JavaScript code in this file.

 The MIT License (MIT)

 Copyright (C) 1997-2020 by Dimitri van Heesch

 Permission is hereby granted, free of charge, to any person obtaining a copy of this software
 and associated documentation files (the "Software"), to deal in the Software without restriction,
 including without limitation the rights to use, copy, modify, merge, publish, distribute,
 sublicense, and/or sell copies of the Software, and to permit persons to whom the Software is
 furnished to do so, subject to the following conditions:

 The above copyright notice and this permission notice shall be included in all copies or
 substantial portions of the Software.

 THE SOFTWARE IS PROVIDED "AS IS", WITHOUT WARRANTY OF ANY KIND, EXPRESS OR IMPLIED, INCLUDING
 BUT NOT LIMITED TO THE WARRANTIES OF MERCHANTABILITY, FITNESS FOR A PARTICULAR PURPOSE AND
 NONINFRINGEMENT. IN NO EVENT SHALL THE AUTHORS OR COPYRIGHT HOLDERS BE LIABLE FOR ANY CLAIM,
 DAMAGES OR OTHER LIABILITY, WHETHER IN AN ACTION OF CONTRACT, TORT OR OTHERWISE, ARISING FROM,
 OUT OF OR IN CONNECTION WITH THE SOFTWARE OR THE USE OR OTHER DEALINGS IN THE SOFTWARE.

 @licend  The above is the entire license notice for the JavaScript code in this file
*/
var NAVTREE =
[
  [ "smlq_sfw", "index.html", [
    [ "smlq_sfw Architecture", "index.html", "index" ],
    [ "Coding conventions", "md_docs_2CODING__CONVENTIONS.html", [
      [ "Logging", "md_docs_2CODING__CONVENTIONS.html#logging", null ],
      [ "Secrets in memory", "md_docs_2CODING__CONVENTIONS.html#secrets-in-memory", null ],
      [ "String formatting", "md_docs_2CODING__CONVENTIONS.html#string-formatting", null ],
      [ "Error handling", "md_docs_2CODING__CONVENTIONS.html#error-handling", null ],
      [ "Types and trace ids", "md_docs_2CODING__CONVENTIONS.html#types-and-trace-ids", null ],
      [ "Metrics and health", "md_docs_2CODING__CONVENTIONS.html#metrics-and-health", null ],
      [ "Processes", "md_docs_2CODING__CONVENTIONS.html#processes", null ],
      [ "Compile-time regexes", "md_docs_2CODING__CONVENTIONS.html#compile-time-regexes", null ],
      [ "JSON integers", "md_docs_2CODING__CONVENTIONS.html#json-integers", null ],
      [ "Compiler-specific behaviour", "md_docs_2CODING__CONVENTIONS.html#compiler-specific-behaviour", null ],
      [ "Comments", "md_docs_2CODING__CONVENTIONS.html#comments", null ],
      [ "Testing", "md_docs_2CODING__CONVENTIONS.html#testing", null ],
      [ "Commit messages", "md_docs_2CODING__CONVENTIONS.html#commit-messages", null ]
    ] ],
    [ "Constructor injection and the composition root", "md_docs_2COMPOSITION.html", [
      [ "Rules", "md_docs_2COMPOSITION.html#rules", null ],
      [ "Current seams", "md_docs_2COMPOSITION.html#current-seams", null ],
      [ "Blocking calls never run on the pool", "md_docs_2COMPOSITION.html#blocking-calls-never-run-on-the-pool", null ],
      [ "Testing consequence", "md_docs_2COMPOSITION.html#testing-consequence", null ],
      [ "The app half", "md_docs_2COMPOSITION.html#the-app-half", null ]
    ] ],
    [ "Configuration", "md_docs_2CONFIGURATION.html", [
      [ "Files", "md_docs_2CONFIGURATION.html#files", null ],
      [ "Keys", "md_docs_2CONFIGURATION.html#keys", null ],
      [ "Validation", "md_docs_2CONFIGURATION.html#validation", null ],
      [ "How the file is read", "md_docs_2CONFIGURATION.html#how-the-file-is-read", null ],
      [ "What a reload applies", "md_docs_2CONFIGURATION.html#what-a-reload-applies", null ],
      [ "Adding a setting", "md_docs_2CONFIGURATION.html#adding-a-setting", null ],
      [ "Security rules", "md_docs_2CONFIGURATION.html#security-rules", null ]
    ] ],
    [ "Contributing to aw::smlq_sfw", "md_docs_2CONTRIBUTING.html", [
      [ "Before you start", "md_docs_2CONTRIBUTING.html#before-you-start", null ],
      [ "Development workflow", "md_docs_2CONTRIBUTING.html#development-workflow", null ],
      [ "Configure and build", "md_docs_2CONTRIBUTING.html#configure-and-build", null ],
      [ "Checks", "md_docs_2CONTRIBUTING.html#checks", null ],
      [ "Commit conventions", "md_docs_2CONTRIBUTING.html#commit-conventions", null ],
      [ "Pull requests", "md_docs_2CONTRIBUTING.html#pull-requests", null ],
      [ "Questions", "md_docs_2CONTRIBUTING.html#questions", null ],
      [ "License", "md_docs_2CONTRIBUTING.html#license", null ]
    ] ],
    [ "Debt", "md_docs_2DEBT.html", null ],
    [ "Dependency licenses", "md_docs_2DEPENDENCIES.html", [
      [ "Current dependencies", "md_docs_2DEPENDENCIES.html#current-dependencies", null ],
      [ "What is pinned, and what floats", "md_docs_2DEPENDENCIES.html#what-is-pinned-and-what-floats", null ],
      [ "License policy", "md_docs_2DEPENDENCIES.html#license-policy", null ],
      [ "Upstream references", "md_docs_2DEPENDENCIES.html#upstream-references", null ]
    ] ],
    [ "Deployment", "md_docs_2DEPLOYMENT.html", [
      [ "Ways to run", "md_docs_2DEPLOYMENT.html#ways-to-run", null ],
      [ "Release", "md_docs_2DEPLOYMENT.html#release", null ],
      [ "Starting the bot with a model server", "md_docs_2DEPLOYMENT.html#starting-the-bot-with-a-model-server", null ],
      [ "Replacing a model", "md_docs_2DEPLOYMENT.html#replacing-a-model", null ],
      [ "First-time login", "md_docs_2DEPLOYMENT.html#first-time-login", [
        [ "Re-authentication", "md_docs_2DEPLOYMENT.html#re-authentication", null ]
      ] ],
      [ "Proxy", "md_docs_2DEPLOYMENT.html#proxy", null ],
      [ "Session at rest", "md_docs_2DEPLOYMENT.html#session-at-rest", null ],
      [ "Backups and restore", "md_docs_2DEPLOYMENT.html#backups-and-restore", null ],
      [ "Database migration", "md_docs_2DEPLOYMENT.html#database-migration", null ],
      [ "Health check", "md_docs_2DEPLOYMENT.html#health-check", null ],
      [ "Operating incidents", "md_docs_2DEPLOYMENT.html#operating-incidents", [
        [ "ComfyUI failures", "md_docs_2DEPLOYMENT.html#comfyui-failures", null ],
        [ "Piper / TTS failures", "md_docs_2DEPLOYMENT.html#piper--tts-failures", null ],
        [ "Transcription and web failures", "md_docs_2DEPLOYMENT.html#transcription-and-web-failures", null ],
        [ "Disk pressure", "md_docs_2DEPLOYMENT.html#disk-pressure", null ],
        [ "Rate-limit incidents", "md_docs_2DEPLOYMENT.html#rate-limit-incidents", null ]
      ] ]
    ] ],
    [ "Development", "md_docs_2DEVELOPMENT.html", [
      [ "Toolchains and presets", "md_docs_2DEVELOPMENT.html#toolchains-and-presets", null ],
      [ "Toolchains", "md_docs_2DEVELOPMENT.html#toolchains", null ],
      [ "Build loop", "md_docs_2DEVELOPMENT.html#build-loop", null ],
      [ "Conan and lockfiles", "md_docs_2DEVELOPMENT.html#conan-and-lockfiles", null ],
      [ "Warnings and sanitizers", "md_docs_2DEVELOPMENT.html#warnings-and-sanitizers", null ],
      [ "Coverage", "md_docs_2DEVELOPMENT.html#coverage", null ],
      [ "Architecture rules", "md_docs_2DEVELOPMENT.html#architecture-rules", null ]
    ] ],
    [ "Docker Compose", "md_docs_2DOCKER.html", [
      [ "Compose services", "md_docs_2DOCKER.html#compose-services", null ],
      [ "Development and production Compose", "md_docs_2DOCKER.html#development-and-production-compose", null ],
      [ "Profiles", "md_docs_2DOCKER.html#profiles", null ],
      [ "Observability profile", "md_docs_2DOCKER.html#observability-profile", null ]
    ] ],
    [ "Domain boundaries", "md_docs_2DOMAIN__BOUNDARIES.html", [
      [ "The two seams", "md_docs_2DOMAIN__BOUNDARIES.html#the-two-seams", null ],
      [ "Allowed edges", "md_docs_2DOMAIN__BOUNDARIES.html#allowed-edges", null ],
      [ "Inside a domain: the <span class=\"tt\">src/</span> ladders", "md_docs_2DOMAIN__BOUNDARIES.html#inside-a-domain-the-src-ladders", null ],
      [ "The tool contract crosses as a query", "md_docs_2DOMAIN__BOUNDARIES.html#the-tool-contract-crosses-as-a-query", null ],
      [ "Adding an interaction", "md_docs_2DOMAIN__BOUNDARIES.html#adding-an-interaction", null ],
      [ "When not to use the bus", "md_docs_2DOMAIN__BOUNDARIES.html#when-not-to-use-the-bus", null ],
      [ "The lane", "md_docs_2DOMAIN__BOUNDARIES.html#the-lane", null ],
      [ "Semantics that shape the code", "md_docs_2DOMAIN__BOUNDARIES.html#semantics-that-shape-the-code", null ],
      [ "A future network transport", "md_docs_2DOMAIN__BOUNDARIES.html#a-future-network-transport", null ]
    ] ],
    [ "Domain rules", "md_docs_2DOMAIN__RULES.html", [
      [ "How to read an entry", "md_docs_2DOMAIN__RULES.html#how-to-read-an-entry", null ],
      [ "Access — who may interact", "md_docs_2DOMAIN__RULES.html#access--who-may-interact", null ],
      [ "Chat — which inbound messages are answered", "md_docs_2DOMAIN__RULES.html#chat--which-inbound-messages-are-answered", null ],
      [ "Rate — how much", "md_docs_2DOMAIN__RULES.html#rate--how-much", null ],
      [ "Brain — in which order conversations are answered", "md_docs_2DOMAIN__RULES.html#brain--in-which-order-conversations-are-answered", null ],
      [ "Memory — what is remembered, and how the reply uses it", "md_docs_2DOMAIN__RULES.html#memory--what-is-remembered-and-how-the-reply-uses-it", null ],
      [ "Content — what may be sent, and how a refusal is reported", "md_docs_2DOMAIN__RULES.html#content--what-may-be-sent-and-how-a-refusal-is-reported", null ],
      [ "Gaps", "md_docs_2DOMAIN__RULES.html#gaps", null ]
    ] ],
    [ "Access scenarios", "md_docs_2e2e_2access.html", [
      [ "Notes", "md_docs_2e2e_2access.html#notes", null ]
    ] ],
    [ "Attitude scenarios", "md_docs_2e2e_2attitude.html", null ],
    [ "Backup scenarios", "md_docs_2e2e_2backups.html", [
      [ "Notes", "md_docs_2e2e_2backups.html#notes-1", null ]
    ] ],
    [ "Configuration", "md_docs_2e2e_2configuration.html", [
      [ "Fixtures", "md_docs_2e2e_2configuration.html#fixtures", [
        [ "E2E-CONFIG-01 — The path is <span class=\"tt\">--config</span>, then <span class=\"tt\">SMLQ_CONFIG_PATH</span>, then <span class=\"tt\">./config.json</span>; a run with no file aborts", "md_docs_2e2e_2configuration.html#e2e-config-01--the-path-is---config-then-smlq_config_path-then-configjson-a-run-with-no-file-aborts", null ],
        [ "E2E-CONFIG-02 — A file past the 1 MiB ceiling is a <span class=\"tt\">config_read_fail</span> before it is read", "md_docs_2e2e_2configuration.html#e2e-config-02--a-file-past-the-1-mib-ceiling-is-a-config_read_fail-before-it-is-read", null ],
        [ "E2E-CONFIG-03 — <span class=\"tt\">extends</span> resolves the base one level; the local template overrides the container paths", "md_docs_2e2e_2configuration.html#e2e-config-03--extends-resolves-the-base-one-level-the-local-template-overrides-the-container-paths", null ],
        [ "E2E-CONFIG-04 — An unknown key is refused by its dot path with <span class=\"tt\">config_invalid</span>", "md_docs_2e2e_2configuration.html#e2e-config-04--an-unknown-key-is-refused-by-its-dot-path-with-config_invalid", null ],
        [ "E2E-CONFIG-05 — A number out of its documented range is refused by name, never truncated or wrapped", "md_docs_2e2e_2configuration.html#e2e-config-05--a-number-out-of-its-documented-range-is-refused-by-name-never-truncated-or-wrapped", null ],
        [ "E2E-CONFIG-06 — An endpoint is refused for userinfo, query, fragment, whitespace, a control byte or a trailing slash", "md_docs_2e2e_2configuration.html#e2e-config-06--an-endpoint-is-refused-for-userinfo-query-fragment-whitespace-a-control-byte-or-a-trailing-slash", null ],
        [ "E2E-CONFIG-07 — <span class=\"tt\">metrics_bind</span> is <span class=\"tt\">host:port</span> with a bracketed IPv6 host and a port in 1–65535; a busy port is exit 1", "md_docs_2e2e_2configuration.html#e2e-config-07--metrics_bind-is-hostport-with-a-bracketed-ipv6-host-and-a-port-in-165535-a-busy-port-is-exit-1", null ],
        [ "E2E-CONFIG-08 — A refusal names the setting and never the value it was given", "md_docs_2e2e_2configuration.html#e2e-config-08--a-refusal-names-the-setting-and-never-the-value-it-was-given", null ],
        [ "E2E-CONFIG-09 — A reload applies <span class=\"tt\">llm.system_prompt</span> and <span class=\"tt\">logging.level</span>; the next turn is the new persona", "md_docs_2e2e_2configuration.html#e2e-config-09--a-reload-applies-llmsystem_prompt-and-logginglevel-the-next-turn-is-the-new-persona", null ],
        [ "E2E-CONFIG-10 — Every other key is restart-only: one <span class=\"tt\">Info</span> names it, the running value stays", "md_docs_2e2e_2configuration.html#e2e-config-10--every-other-key-is-restart-only-one-info-names-it-the-running-value-stays", null ],
        [ "E2E-CONFIG-11 — A replacement that fails any rule changes nothing and is one <span class=\"tt\">Error</span> with <span class=\"tt\">config_reload_failed</span>", "md_docs_2e2e_2configuration.html#e2e-config-11--a-replacement-that-fails-any-rule-changes-nothing-and-is-one-error-with-config_reload_failed", null ],
        [ "E2E-CONFIG-12 — The <span class=\"tt\">image</span> section is read; an endpoint with userinfo or an empty directory is refused by name", "md_docs_2e2e_2configuration.html#e2e-config-12--the-image-section-is-read-an-endpoint-with-userinfo-or-an-empty-directory-is-refused-by-name", null ],
        [ "E2E-CONFIG-13 — The <span class=\"tt\">voice</span> section is read; a wrong scheme, another engine or a zero bound is refused by name", "md_docs_2e2e_2configuration.html#e2e-config-13--the-voice-section-is-read-a-wrong-scheme-another-engine-or-a-zero-bound-is-refused-by-name", null ]
      ] ],
      [ "Note", "md_docs_2e2e_2configuration.html#note", null ]
    ] ],
    [ "Inbound filter scenarios", "md_docs_2e2e_2inbound-filter.html", [
      [ "Notes", "md_docs_2e2e_2inbound-filter.html#notes-2", null ]
    ] ],
    [ "Live reply", "md_docs_2e2e_2live-reply.html", [
      [ "Notes", "md_docs_2e2e_2live-reply.html#notes-3", null ]
    ] ],
    [ "Model reply", "md_docs_2e2e_2llm-reply.html", [
      [ "Notes", "md_docs_2e2e_2llm-reply.html#notes-4", null ]
    ] ],
    [ "MCP", "md_docs_2e2e_2mcp.html", null ],
    [ "Media scenarios", "md_docs_2e2e_2media.html", null ],
    [ "Memory scenarios", "md_docs_2e2e_2memory.html", [
      [ "Notes", "md_docs_2e2e_2memory.html#notes-5", null ]
    ] ],
    [ "Observability", "md_docs_2e2e_2observability.html", [
      [ "Notes", "md_docs_2e2e_2observability.html#notes-6", null ]
    ] ],
    [ "Photos", "md_docs_2e2e_2photos.html", null ],
    [ "Model providers", "md_docs_2e2e_2providers.html", null ],
    [ "Rate", "md_docs_2e2e_2rate.html", [
      [ "Drive note", "md_docs_2e2e_2rate.html#drive-note", null ]
    ] ],
    [ "CLI and process", "md_docs_2e2e_2runtime-cli.html", [
      [ "Fixtures", "md_docs_2e2e_2runtime-cli.html#fixtures-1", [
        [ "E2E-CLI-01 — <span class=\"tt\">--version</span>, <span class=\"tt\">-v</span>, <span class=\"tt\">--help</span>, <span class=\"tt\">-h</span> print and exit 0 in an empty directory with no credentials", "md_docs_2e2e_2runtime-cli.html#e2e-cli-01----version--v---help--h-print-and-exit-0-in-an-empty-directory-with-no-credentials", null ],
        [ "E2E-CLI-02 — The <span class=\"tt\">--version</span> text carries the same <span class=\"tt\">version</span> and <span class=\"tt\">revision</span> as the start-up <span class=\"tt\">Info</span> record", "md_docs_2e2e_2runtime-cli.html#e2e-cli-02--the---version-text-carries-the-same-version-and-revision-as-the-start-up-info-record", null ],
        [ "E2E-CLI-03 — A configuration error is on the console at <span class=\"tt\">Critical</span> with exit 1 before the file sink is trusted", "md_docs_2e2e_2runtime-cli.html#e2e-cli-03--a-configuration-error-is-on-the-console-at-critical-with-exit-1-before-the-file-sink-is-trusted", null ],
        [ "E2E-CLI-04 — SIGINT and SIGTERM shut the run down cleanly with exit 0 and leave the last turn journalled", "md_docs_2e2e_2runtime-cli.html#e2e-cli-04--sigint-and-sigterm-shut-the-run-down-cleanly-with-exit-0-and-leave-the-last-turn-journalled", null ],
        [ "E2E-CLI-05 — The exit-2 family: TDLib rejects the proxy or session, the channel ends on its own, Telegram stays unreachable", "md_docs_2e2e_2runtime-cli.html#e2e-cli-05--the-exit-2-family-tdlib-rejects-the-proxy-or-session-the-channel-ends-on-its-own-telegram-stays-unreachable", null ],
        [ "E2E-CLI-06 — What the fake client drives instead: receive failures past <span class=\"tt\">telegram.receive_failure_limit</span> end the channel", "md_docs_2e2e_2runtime-cli.html#e2e-cli-06--what-the-fake-client-drives-instead-receive-failures-past-telegramreceive_failure_limit-end-the-channel", null ],
        [ "E2E-CLI-07 — Exit 3: a start-up resource the process cannot open", "md_docs_2e2e_2runtime-cli.html#e2e-cli-07--exit-3-a-start-up-resource-the-process-cannot-open", null ],
        [ "E2E-CLI-08 — <span class=\"tt\">--import-history</span> is a command before the channel: one summary record, twice writes nothing, unreadable path exit 1", "md_docs_2e2e_2runtime-cli.html#e2e-cli-08----import-history-is-a-command-before-the-channel-one-summary-record-twice-writes-nothing-unreadable-path-exit-1", null ],
        [ "E2E-CLI-09 — <span class=\"tt\">--approve-personality</span> prints one record and exits 0; a refused profile writes nothing", "md_docs_2e2e_2runtime-cli.html#e2e-cli-09----approve-personality-prints-one-record-and-exits-0-a-refused-profile-writes-nothing", null ],
        [ "E2E-CLI-10 — <span class=\"tt\">--limit</span> defaults to twenty turns and caps at 500, and <span class=\"tt\">make traces</span> / <span class=\"tt\">make trace</span> are its wrappers", "md_docs_2e2e_2runtime-cli.html#e2e-cli-10----limit-defaults-to-twenty-turns-and-caps-at-500-and-make-traces--make-trace-are-its-wrappers", null ],
        [ "E2E-CLI-11 — A trace command's refusals: an unknown id, a malformed id or limit, a database that is not there", "md_docs_2e2e_2runtime-cli.html#e2e-cli-11--a-trace-commands-refusals-an-unknown-id-a-malformed-id-or-limit-a-database-that-is-not-there", null ],
        [ "E2E-CLI-13 — <span class=\"tt\">--eval-turn</span> runs one plain reply through the headless graph, with no Telegram and a temporary store", "md_docs_2e2e_2runtime-cli.html#e2e-cli-13----eval-turn-runs-one-plain-reply-through-the-headless-graph-with-no-telegram-and-a-temporary-store", null ],
        [ "E2E-CLI-12 — The Compose entry points: the release image read-only with state on volumes, scraped on <span class=\"tt\">0.0.0.0</span>", "md_docs_2e2e_2runtime-cli.html#e2e-cli-12--the-compose-entry-points-the-release-image-read-only-with-state-on-volumes-scraped-on-0000", null ]
      ] ]
    ] ],
    [ "Turn flow", "md_docs_2e2e_2turn-flow.html", null ],
    [ "Voice", "md_docs_2e2e_2voice.html", null ],
    [ "Web retrieval", "md_docs_2e2e_2web-retrieval.html", null ],
    [ "Web", "md_docs_2e2e_2web.html", null ],
    [ "E2E scenarios", "md_docs_2E2E__SCENARIOS.html", [
      [ "How to read a case", "md_docs_2E2E__SCENARIOS.html#how-to-read-a-case", null ],
      [ "The assertion surfaces", "md_docs_2E2E__SCENARIOS.html#the-assertion-surfaces", null ],
      [ "The drive surfaces", "md_docs_2E2E__SCENARIOS.html#the-drive-surfaces", null ],
      [ "The <span class=\"tt\">make e2e</span> contract", "md_docs_2E2E__SCENARIOS.html#the-make-e2e-contract", null ],
      [ "The files", "md_docs_2E2E__SCENARIOS.html#the-files", null ],
      [ "Ground rules", "md_docs_2E2E__SCENARIOS.html#ground-rules", null ]
    ] ],
    [ "AI evals", "md_docs_2EVALS.html", [
      [ "The two modes", "md_docs_2EVALS.html#the-two-modes", [
        [ "Pipeline mode (default)", "md_docs_2EVALS.html#pipeline-mode-default", null ],
        [ "Model mode", "md_docs_2EVALS.html#model-mode", null ]
      ] ],
      [ "What it runs", "md_docs_2EVALS.html#what-it-runs", null ],
      [ "The case format", "md_docs_2EVALS.html#the-case-format", null ],
      [ "Model candidates", "md_docs_2EVALS.html#model-candidates", null ],
      [ "Embedding candidates", "md_docs_2EVALS.html#embedding-candidates", null ],
      [ "Limits", "md_docs_2EVALS.html#limits", null ]
    ] ],
    [ "Event flow", "md_docs_2EVENT__FLOW.html", [
      [ "A message, end to end", "md_docs_2EVENT__FLOW.html#a-message-end-to-end", [
        [ "1. The channel receives and filters", "md_docs_2EVENT__FLOW.html#autotoc_md1-the-channel-receives-and-filters", null ],
        [ "2. The channel publishes the fact", "md_docs_2EVENT__FLOW.html#autotoc_md2-the-channel-publishes-the-fact", null ],
        [ "3. The intake turns a request into a turn", "md_docs_2EVENT__FLOW.html#autotoc_md3-the-intake-turns-a-request-into-a-turn", null ],
        [ "4. The channel executes the reply", "md_docs_2EVENT__FLOW.html#autotoc_md4-the-channel-executes-the-reply", null ],
        [ "5. The channel publishes what was sent", "md_docs_2EVENT__FLOW.html#autotoc_md5-the-channel-publishes-what-was-sent", null ],
        [ "6. A terminal failure stops the process", "md_docs_2EVENT__FLOW.html#autotoc_md6-a-terminal-failure-stops-the-process", null ]
      ] ],
      [ "The error contract", "md_docs_2EVENT__FLOW.html#the-error-contract", null ],
      [ "The reply pipeline", "md_docs_2EVENT__FLOW.html#the-reply-pipeline", null ],
      [ "A reply sent while it is written", "md_docs_2EVENT__FLOW.html#a-reply-sent-while-it-is-written", null ],
      [ "The proactive turn", "md_docs_2EVENT__FLOW.html#the-proactive-turn", null ],
      [ "The deferred turn", "md_docs_2EVENT__FLOW.html#the-deferred-turn", null ],
      [ "The owner command", "md_docs_2EVENT__FLOW.html#the-owner-command", null ],
      [ "A web document", "md_docs_2EVENT__FLOW.html#a-web-document", null ],
      [ "Every arrow is an event", "md_docs_2EVENT__FLOW.html#every-arrow-is-an-event", null ]
    ] ],
    [ "Fuzzing", "md_docs_2FUZZING.html", [
      [ "Targets", "md_docs_2FUZZING.html#targets", null ],
      [ "The preset", "md_docs_2FUZZING.html#the-preset", null ],
      [ "Running", "md_docs_2FUZZING.html#running", null ],
      [ "Before a commit", "md_docs_2FUZZING.html#before-a-commit", null ],
      [ "Adding a target", "md_docs_2FUZZING.html#adding-a-target", null ],
      [ "CI", "md_docs_2FUZZING.html#ci", null ]
    ] ],
    [ "The model client", "md_docs_2LLM.html", [
      [ "The reply contract", "md_docs_2LLM.html#the-reply-contract", [
        [ "The static prefix and caching", "md_docs_2LLM.html#the-static-prefix-and-caching", null ]
      ] ],
      [ "What a turn is accepted as", "md_docs_2LLM.html#what-a-turn-is-accepted-as", null ],
      [ "Deadlines and retries", "md_docs_2LLM.html#deadlines-and-retries", [
        [ "Fallthrough", "md_docs_2LLM.html#fallthrough", null ]
      ] ],
      [ "Streaming", "md_docs_2LLM.html#streaming", null ],
      [ "The transport", "md_docs_2LLM.html#the-transport", null ],
      [ "What the client logs", "md_docs_2LLM.html#what-the-client-logs", null ],
      [ "Embeddings", "md_docs_2LLM.html#embeddings", null ],
      [ "Reranking", "md_docs_2LLM.html#reranking", null ],
      [ "Structured side calls", "md_docs_2LLM.html#structured-side-calls", null ],
      [ "Hearing: the speech client", "md_docs_2LLM.html#hearing-the-speech-client", null ],
      [ "Speech: the synthesizer", "md_docs_2LLM.html#speech-the-synthesizer", null ],
      [ "Speech: the record_audio tool", "md_docs_2LLM.html#speech-the-record_audio-tool", null ],
      [ "Seeing: the describer", "md_docs_2LLM.html#seeing-the-describer", null ],
      [ "Drawing: the character brief", "md_docs_2LLM.html#drawing-the-character-brief", null ],
      [ "Drawing: the image generator", "md_docs_2LLM.html#drawing-the-image-generator", null ],
      [ "Drawing: the photo", "md_docs_2LLM.html#drawing-the-photo", null ],
      [ "What pins this contract", "md_docs_2LLM.html#what-pins-this-contract", null ]
    ] ],
    [ "Running locally", "md_docs_2LOCAL.html", [
      [ "From source, on the host", "md_docs_2LOCAL.html#from-source-on-the-host", null ],
      [ "The ways to run it", "md_docs_2LOCAL.html#the-ways-to-run-it", null ],
      [ "The development container", "md_docs_2LOCAL.html#the-development-container", null ],
      [ "Test double for HTTP services", "md_docs_2LOCAL.html#test-double-for-http-services", null ]
    ] ],
    [ "Memory", "md_docs_2MEMORY.html", [
      [ "The database", "md_docs_2MEMORY.html#the-database", null ],
      [ "Schema", "md_docs_2MEMORY.html#schema", null ],
      [ "Notes", "md_docs_2MEMORY.html#notes-7", null ],
      [ "Retention", "md_docs_2MEMORY.html#retention", null ],
      [ "Backups", "md_docs_2MEMORY.html#backups", null ],
      [ "History import", "md_docs_2MEMORY.html#history-import", null ],
      [ "Personality", "md_docs_2MEMORY.html#personality", [
        [ "Human typos", "md_docs_2MEMORY.html#human-typos", null ]
      ] ],
      [ "Attitude", "md_docs_2MEMORY.html#attitude", null ],
      [ "Mood", "md_docs_2MEMORY.html#mood", null ],
      [ "Prompt", "md_docs_2MEMORY.html#prompt", [
        [ "Prompt budget", "md_docs_2MEMORY.html#prompt-budget", null ],
        [ "One reply per burst", "md_docs_2MEMORY.html#one-reply-per-burst", null ]
      ] ],
      [ "Recall", "md_docs_2MEMORY.html#recall", [
        [ "The embedding server", "md_docs_2MEMORY.html#the-embedding-server", null ],
        [ "The reranker", "md_docs_2MEMORY.html#the-reranker", null ],
        [ "Generation and search", "md_docs_2MEMORY.html#generation-and-search", null ],
        [ "Recall failures", "md_docs_2MEMORY.html#recall-failures", null ]
      ] ],
      [ "Facts", "md_docs_2MEMORY.html#facts", [
        [ "Extraction", "md_docs_2MEMORY.html#extraction", null ],
        [ "Prompt section", "md_docs_2MEMORY.html#prompt-section", null ]
      ] ],
      [ "The management audit", "md_docs_2MEMORY.html#the-management-audit", null ],
      [ "Failures", "md_docs_2MEMORY.html#failures", null ],
      [ "Observability", "md_docs_2MEMORY.html#observability-1", null ],
      [ "Tests", "md_docs_2MEMORY.html#tests", null ]
    ] ],
    [ "Modules", "md_docs_2MODULES.html", [
      [ "Directory structure", "md_docs_2MODULES.html#directory-structure", null ],
      [ "The dependency graph", "md_docs_2MODULES.html#the-dependency-graph", null ],
      [ "The graph guard", "md_docs_2MODULES.html#the-graph-guard", null ],
      [ "Registering a domain", "md_docs_2MODULES.html#registering-a-domain", null ],
      [ "OS primitives", "md_docs_2MODULES.html#os-primitives", null ],
      [ "Windows", "md_docs_2MODULES.html#windows", null ]
    ] ],
    [ "smlq_sfw Roadmap", "md_docs_2ROADMAP.html", [
      [ "Delivered", "md_docs_2ROADMAP.html#delivered", null ],
      [ "Planned phases", "md_docs_2ROADMAP.html#planned-phases", null ],
      [ "Retrieval backlog", "md_docs_2ROADMAP.html#retrieval-backlog", null ],
      [ "How the tree grows", "md_docs_2ROADMAP.html#how-the-tree-grows", null ],
      [ "Beyond the plans", "md_docs_2ROADMAP.html#beyond-the-plans", null ],
      [ "Nothing lands ahead of its phase", "md_docs_2ROADMAP.html#nothing-lands-ahead-of-its-phase", null ]
    ] ],
    [ "Runtime", "md_docs_2RUNTIME.html", [
      [ "Command line", "md_docs_2RUNTIME.html#command-line", null ],
      [ "Exit codes", "md_docs_2RUNTIME.html#exit-codes", null ],
      [ "Turn traces", "md_docs_2RUNTIME.html#turn-traces", null ],
      [ "Logging", "md_docs_2RUNTIME.html#logging-1", null ],
      [ "Health endpoint", "md_docs_2RUNTIME.html#health-endpoint", null ],
      [ "Startup and shutdown", "md_docs_2RUNTIME.html#startup-and-shutdown", null ],
      [ "Live reload", "md_docs_2RUNTIME.html#live-reload", null ]
    ] ],
    [ "❤️ aw::smlq_sfw", "md_README.html", [
      [ "What it is", "md_README.html#what-it-is", null ],
      [ "What it does", "md_README.html#what-it-does", null ],
      [ "Requirements", "md_README.html#requirements", null ],
      [ "Quick start", "md_README.html#quick-start", [
        [ "Build and test (no credentials or models needed)", "md_README.html#build-and-test-no-credentials-or-models-needed", null ],
        [ "Run the bot", "md_README.html#run-the-bot", null ]
      ] ],
      [ "Architecture", "md_README.html#architecture", null ],
      [ "Tech Stack", "md_README.html#tech-stack", null ],
      [ "Documentation", "md_README.html#documentation", null ],
      [ "License", "md_README.html#license-1", null ]
    ] ],
    [ "Security policy", "md_SECURITY.html", [
      [ "Supported versions", "md_SECURITY.html#supported-versions", null ],
      [ "Reporting a vulnerability", "md_SECURITY.html#reporting-a-vulnerability", null ],
      [ "What counts as a vulnerability", "md_SECURITY.html#what-counts-as-a-vulnerability", null ],
      [ "Safe harbour", "md_SECURITY.html#safe-harbour", null ]
    ] ],
    [ "CHANGELOG", "md_CHANGELOG.html", [
      [ "Changelog", "md_CHANGELOG.html#changelog", [
        [ "[1.7.0] - 2026-12-16", "md_CHANGELOG.html#autotoc_md170---2026-12-16", [
          [ "Added", "md_CHANGELOG.html#added", null ],
          [ "Changed", "md_CHANGELOG.html#changed", null ],
          [ "Fixed", "md_CHANGELOG.html#fixed", null ]
        ] ],
        [ "[1.6.0] - 2026-12-11", "md_CHANGELOG.html#autotoc_md160---2026-12-11", [
          [ "Added", "md_CHANGELOG.html#added-1", null ],
          [ "Changed", "md_CHANGELOG.html#changed-1", null ],
          [ "Fixed", "md_CHANGELOG.html#fixed-1", null ]
        ] ],
        [ "[1.5.0] - 2026-12-10", "md_CHANGELOG.html#autotoc_md150---2026-12-10", [
          [ "Added", "md_CHANGELOG.html#added-2", null ],
          [ "Changed", "md_CHANGELOG.html#changed-2", null ],
          [ "Fixed", "md_CHANGELOG.html#fixed-2", null ]
        ] ],
        [ "[1.4.0] - 2026-12-09", "md_CHANGELOG.html#autotoc_md140---2026-12-09", [
          [ "Added", "md_CHANGELOG.html#added-3", null ],
          [ "Changed", "md_CHANGELOG.html#changed-3", null ],
          [ "Fixed", "md_CHANGELOG.html#fixed-3", null ]
        ] ],
        [ "[1.3.0] - 2026-12-07", "md_CHANGELOG.html#autotoc_md130---2026-12-07", [
          [ "Added", "md_CHANGELOG.html#added-4", null ],
          [ "Changed", "md_CHANGELOG.html#changed-4", null ],
          [ "Fixed", "md_CHANGELOG.html#fixed-4", null ]
        ] ],
        [ "[1.2.0] - 2026-12-06", "md_CHANGELOG.html#autotoc_md120---2026-12-06", [
          [ "Added", "md_CHANGELOG.html#added-5", null ],
          [ "Changed", "md_CHANGELOG.html#changed-5", null ],
          [ "Fixed", "md_CHANGELOG.html#fixed-5", null ]
        ] ],
        [ "[1.1.0] - 2026-12-06", "md_CHANGELOG.html#autotoc_md110---2026-12-06", [
          [ "Added", "md_CHANGELOG.html#added-6", null ],
          [ "Changed", "md_CHANGELOG.html#changed-6", null ],
          [ "Fixed", "md_CHANGELOG.html#fixed-6", null ]
        ] ],
        [ "[1.0.0] - 2026-12-05", "md_CHANGELOG.html#autotoc_md100---2026-12-05", [
          [ "Breaking", "md_CHANGELOG.html#breaking", null ],
          [ "Added", "md_CHANGELOG.html#added-7", null ],
          [ "Changed", "md_CHANGELOG.html#changed-7", null ],
          [ "Fixed", "md_CHANGELOG.html#fixed-7", null ]
        ] ],
        [ "[0.0.9] - 2026-12-03", "md_CHANGELOG.html#autotoc_md009---2026-12-03", [
          [ "Changed", "md_CHANGELOG.html#changed-8", null ]
        ] ],
        [ "[0.0.8] - 2026-12-02", "md_CHANGELOG.html#autotoc_md008---2026-12-02", [
          [ "Changed", "md_CHANGELOG.html#changed-9", null ]
        ] ]
      ] ]
    ] ],
    [ "character_spec", "md_tools_2ComfyUI_2character__spec.html", [
      [ "Character Specification: Samantha Lambarquni", "md_tools_2ComfyUI_2character__spec.html#character-specification-samantha-lambarquni", [
        [ "1. Meta Data", "md_tools_2ComfyUI_2character__spec.html#autotoc_md1-meta-data", null ],
        [ "2. Identity", "md_tools_2ComfyUI_2character__spec.html#autotoc_md2-identity", null ],
        [ "3. Body Build", "md_tools_2ComfyUI_2character__spec.html#autotoc_md3-body-build", null ],
        [ "4. Facial Architecture", "md_tools_2ComfyUI_2character__spec.html#autotoc_md4-facial-architecture", null ],
        [ "5. Hair Colour and Texture", "md_tools_2ComfyUI_2character__spec.html#autotoc_md5-hair-colour-and-texture", null ],
        [ "6. Hair Style", "md_tools_2ComfyUI_2character__spec.html#autotoc_md6-hair-style", null ],
        [ "7. Skin and Modification Details", "md_tools_2ComfyUI_2character__spec.html#autotoc_md7-skin-and-modification-details", null ],
        [ "8. Piercings and Permanent Accessories", "md_tools_2ComfyUI_2character__spec.html#autotoc_md8-piercings-and-permanent-accessories", null ],
        [ "9. Style and Wardrobe", "md_tools_2ComfyUI_2character__spec.html#autotoc_md9-style-and-wardrobe", null ],
        [ "10. Mirroring and Perspective Rules", "md_tools_2ComfyUI_2character__spec.html#autotoc_md10-mirroring-and-perspective-rules", null ]
      ] ]
    ] ],
    [ "Namespaces", "namespaces.html", [
      [ "Namespace List", "namespaces.html", "namespaces_dup" ],
      [ "Namespace Members", "namespacemembers.html", [
        [ "All", "namespacemembers.html", "namespacemembers_dup" ],
        [ "Functions", "namespacemembers_func.html", "namespacemembers_func" ],
        [ "Variables", "namespacemembers_vars.html", "namespacemembers_vars" ],
        [ "Typedefs", "namespacemembers_type.html", null ],
        [ "Enumerations", "namespacemembers_enum.html", null ]
      ] ]
    ] ],
    [ "Concepts", "concepts.html", "concepts" ],
    [ "Classes", "annotated.html", [
      [ "Class List", "annotated.html", "annotated_dup" ],
      [ "Class Index", "classes.html", null ],
      [ "Class Hierarchy", "hierarchy.html", "hierarchy" ],
      [ "Class Members", "functions.html", [
        [ "All", "functions.html", "functions_dup" ],
        [ "Functions", "functions_func.html", "functions_func" ],
        [ "Variables", "functions_vars.html", "functions_vars" ],
        [ "Typedefs", "functions_type.html", null ],
        [ "Enumerations", "functions_enum.html", null ],
        [ "Related Symbols", "functions_rela.html", null ]
      ] ]
    ] ],
    [ "Files", "files.html", [
      [ "File List", "files.html", "files_dup" ],
      [ "File Members", "globals.html", [
        [ "All", "globals.html", "globals_dup" ],
        [ "Functions", "globals_func.html", "globals_func" ],
        [ "Variables", "globals_vars.html", null ],
        [ "Typedefs", "globals_type.html", null ],
        [ "Enumerations", "globals_enum.html", null ]
      ] ]
    ] ]
  ] ]
];

var NAVTREEINDEX =
[
"001__conversation__messages_8hpp.html",
"classFakeManagement.html#ae0f4421cbcdf2a703be857de31d9dff4",
"classaw_1_1smlq__sfw_1_1app_1_1testing_1_1GateManagement.html#ae472c8605ea1603841b580ff36d1ff11",
"classaw_1_1smlq__sfw_1_1brain_1_1ToolRunner.html#ad94e09a167e516184c9c9b8df7637f2e",
"classaw_1_1smlq__sfw_1_1channel__tg_1_1PendingQueries_1_1Wait.html#a443f36fadf999b0201a2ce512573c505",
"classaw_1_1smlq__sfw_1_1channel__tg_1_1testing_1_1RefusingBus.html#a593ca031d4c4705a72ae5f1a13d88e37",
"classaw_1_1smlq__sfw_1_1core_1_1ITelemetry.html#a1d5eebde3087348be7f46a17e5f9574f",
"classaw_1_1smlq__sfw_1_1core_1_1channel_1_1IChannel.html#a136e0e538c136991593c32acbfab1e2e",
"classaw_1_1smlq__sfw_1_1infra_1_1http_1_1SseReader.html#a0f093b429438226c40ba0436238622f8",
"classaw_1_1smlq__sfw_1_1infra_1_1mcp_1_1testing_1_1SharedFakeChild.html#a7bdbccff2a906683e76256081505cd88",
"classaw_1_1smlq__sfw_1_1infra_1_1storage_1_1Statement.html#a80fd071497d878230515db25b2c7364e",
"classaw_1_1smlq__sfw_1_1telemetry_1_1HealthState.html#a9cb0bd378eed92ffbed33be2d4905b31",
"classaw_1_1smlq__sfw_1_1tools_1_1McpToolProvider.html#aa3b0404668009413658cc10145c45f6f",
"classe2e_1_1E2eGraph.html#a8bf0f93ee7a9855be1f4e7b7111dff43",
"core_2include_2core_2character_2character__spec_8hpp_source.html",
"eval__channel_8hpp.html",
"include_2brain_2activity_8hpp_source.html",
"md_docs_2DEPENDENCIES.html#current-dependencies",
"memory__store__factory_8hpp_source.html",
"namespaceaw_1_1smlq__sfw_1_1brain.html#a7478ec8135fc036e8c2cef2d21155ff8",
"namespaceaw_1_1smlq__sfw_1_1channel__tg.html#a53f6c9602fe2874767a170fccd053645a8ca45a59ff1c0504ddc03acfd8df2b80",
"namespaceaw_1_1smlq__sfw_1_1core.html#a4d1d4a58c12bf4bc8cb451f7ca96f021a38881e0a24039dc2621e1d6f86cb71f7",
"namespaceaw_1_1smlq__sfw_1_1core.html#ae1b85e86dd0fd4747486e863772ad2eda35cc49490a9e236cdf98827a72c7183f",
"namespaceaw_1_1smlq__sfw_1_1infra_1_1comfy.html#acd9349cc2af7af7986e5158a58618c9e",
"namespaceaw_1_1smlq__sfw_1_1infra_1_1storage.html#a1b8fa0a4b612fa8f4a4eb4b9e56ae541ad67aa223e0c2171d600f68d008d29c33",
"namespaceaw_1_1smlq__sfw_1_1telemetry.html#af9aa7b45278c37324d5a9be4164b7240",
"photo_8hpp_source.html",
"shared_2platform_2tests_2posix__test_8cpp.html#ac304a37b7925ac6d8f504ef8dc5cdde1",
"structFakeQueries.html#a25e52fadfe42db207c42dbfdeaa7534a",
"structaw_1_1smlq__sfw_1_1app_1_1testing_1_1web_1_1FakeStore.html#a04c5ae3ae97303bea995918226e452a7",
"structaw_1_1smlq__sfw_1_1app_1_1wiring_1_1GraphDeps.html",
"structaw_1_1smlq__sfw_1_1brain_1_1ToolRunOutcome.html#a0ad42e5926a2119851ca7d75179a9f07",
"structaw_1_1smlq__sfw_1_1brain_1_1testing_1_1CountingTelemetry.html#afb5b9ddb560419fcec4dc0c9230520aa",
"structaw_1_1smlq__sfw_1_1brain_1_1testing_1_1Rig.html#a2f90da156e2681fae3560f033ab8f902",
"structaw_1_1smlq__sfw_1_1brain_1_1testing_1_1live_1_1StreamingLlm.html#a5eff7664db69ae3b7af1d9c0d7166408",
"structaw_1_1smlq__sfw_1_1channel__tg_1_1FilterRules.html#a98b8e2c6d287e276b7be19aaa8a212db",
"structaw_1_1smlq__sfw_1_1core_1_1DownloadMediaCommand.html#a10bd51a54fa773d9f61bcc5ca725ff7e",
"structaw_1_1smlq__sfw_1_1core_1_1MoodRecord.html#a7c89c7109b1e7694ccc446759a6d8ce3",
"structaw_1_1smlq__sfw_1_1core_1_1ToolCatalog.html#a9e685e6a6d698dbb86f340142f0669f0",
"structaw_1_1smlq__sfw_1_1core_1_1channel_1_1SendTypingCommand.html#ac5c31e966d0cdba83b397e082deedcbc",
"structaw_1_1smlq__sfw_1_1infra_1_1comfy_1_1ComfyClientOptions.html#ad2b9f92018e772106adaab17252eb62c",
"structaw_1_1smlq__sfw_1_1infra_1_1llm_1_1testing_1_1ScriptedStream.html#afa478e19348a31cac24daff64d986d55",
"structaw_1_1smlq__sfw_1_1infra_1_1mcp_1_1testing_1_1ScriptedTransport_1_1Call.html#a64460669bcd2916961ba8154c61d62d2",
"structaw_1_1smlq__sfw_1_1platform_1_1PrivateDirectory.html",
"structaw_1_1smlq__sfw_1_1telemetry_1_1Telemetry_1_1Impl.html#af9673fb2ac8b76ee5e2c9768b99f3a25",
"structchannel__tg__test_1_1Fixture.html#aceab320af5e613289ac255bfff38701b",
"structtools__test_1_1FakeLlm.html#a2dc70cc7333cca22ac1caf07460e757a",
"structtools__test_1_1FakeTts.html#abd922763f0e8746501ef92b09418441b",
"test__llm_8cpp.html#a8b00716ca26dcdc9b7ff1689237f5be9",
"test__prompt_8cpp.html#a93f5835466fbb6886cc5851b4b42ffdc",
"tool__json_8hpp.html"
];

const SYNCONMSG = 'click to disable panel synchronization';
const SYNCOFFMSG = 'click to enable panel synchronization';
const LISTOFALLMEMBERS = 'List of all members';