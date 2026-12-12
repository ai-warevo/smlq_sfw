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
      [ "Planned dependencies", "md_docs_2DEPENDENCIES.html#planned-dependencies", null ],
      [ "What is pinned, and what floats", "md_docs_2DEPENDENCIES.html#what-is-pinned-and-what-floats", null ],
      [ "License policy", "md_docs_2DEPENDENCIES.html#license-policy", null ],
      [ "Upstream references", "md_docs_2DEPENDENCIES.html#upstream-references", null ]
    ] ],
    [ "Deployment", "md_docs_2DEPLOYMENT.html", [
      [ "Ways to run", "md_docs_2DEPLOYMENT.html#ways-to-run", null ],
      [ "Starting the bot with a model server", "md_docs_2DEPLOYMENT.html#starting-the-bot-with-a-model-server", null ],
      [ "First-time login", "md_docs_2DEPLOYMENT.html#first-time-login", null ],
      [ "Proxy", "md_docs_2DEPLOYMENT.html#proxy", null ],
      [ "Session at rest", "md_docs_2DEPLOYMENT.html#session-at-rest", null ],
      [ "Health check", "md_docs_2DEPLOYMENT.html#health-check", null ]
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
        [ "E2E-CONFIG-12 — The <span class=\"tt\">image</span> section is read; an endpoint with userinfo or an empty directory is refused by name", "md_docs_2e2e_2configuration.html#e2e-config-12--the-image-section-is-read-an-endpoint-with-userinfo-or-an-empty-directory-is-refused-by-name", null ]
      ] ],
      [ "Note", "md_docs_2e2e_2configuration.html#note", null ]
    ] ],
    [ "Inbound filter scenarios", "md_docs_2e2e_2inbound-filter.html", [
      [ "Notes", "md_docs_2e2e_2inbound-filter.html#notes-1", null ]
    ] ],
    [ "Live reply", "md_docs_2e2e_2live-reply.html", [
      [ "Notes", "md_docs_2e2e_2live-reply.html#notes-2", null ]
    ] ],
    [ "Model reply", "md_docs_2e2e_2llm-reply.html", [
      [ "Notes", "md_docs_2e2e_2llm-reply.html#notes-3", null ]
    ] ],
    [ "Media scenarios", "md_docs_2e2e_2media.html", null ],
    [ "Memory scenarios", "md_docs_2e2e_2memory.html", [
      [ "Notes", "md_docs_2e2e_2memory.html#notes-4", null ]
    ] ],
    [ "Observability", "md_docs_2e2e_2observability.html", [
      [ "Notes", "md_docs_2e2e_2observability.html#notes-5", null ]
    ] ],
    [ "Photos", "md_docs_2e2e_2photos.html", null ],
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
        [ "E2E-CLI-12 — The Compose entry points: the release image read-only with state on volumes, scraped on <span class=\"tt\">0.0.0.0</span>", "md_docs_2e2e_2runtime-cli.html#e2e-cli-12--the-compose-entry-points-the-release-image-read-only-with-state-on-volumes-scraped-on-0000", null ]
      ] ]
    ] ],
    [ "Turn flow", "md_docs_2e2e_2turn-flow.html", null ],
    [ "E2E scenarios", "md_docs_2E2E__SCENARIOS.html", [
      [ "How to read a case", "md_docs_2E2E__SCENARIOS.html#how-to-read-a-case", null ],
      [ "The assertion surfaces", "md_docs_2E2E__SCENARIOS.html#the-assertion-surfaces", null ],
      [ "The drive surfaces", "md_docs_2E2E__SCENARIOS.html#the-drive-surfaces", null ],
      [ "The <span class=\"tt\">make e2e</span> contract", "md_docs_2E2E__SCENARIOS.html#the-make-e2e-contract", null ],
      [ "The files", "md_docs_2E2E__SCENARIOS.html#the-files", null ],
      [ "Ground rules", "md_docs_2E2E__SCENARIOS.html#ground-rules", null ]
    ] ],
    [ "AI evals", "md_docs_2EVALS.html", [
      [ "What it runs", "md_docs_2EVALS.html#what-it-runs", null ],
      [ "The case format", "md_docs_2EVALS.html#the-case-format", null ],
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
      [ "The reply contract", "md_docs_2LLM.html#the-reply-contract", null ],
      [ "What a turn is accepted as", "md_docs_2LLM.html#what-a-turn-is-accepted-as", null ],
      [ "Deadlines and retries", "md_docs_2LLM.html#deadlines-and-retries", null ],
      [ "Streaming", "md_docs_2LLM.html#streaming", null ],
      [ "The transport", "md_docs_2LLM.html#the-transport", null ],
      [ "What the client logs", "md_docs_2LLM.html#what-the-client-logs", null ],
      [ "Embeddings", "md_docs_2LLM.html#embeddings", null ],
      [ "Structured side calls", "md_docs_2LLM.html#structured-side-calls", null ],
      [ "Hearing: the speech client", "md_docs_2LLM.html#hearing-the-speech-client", null ],
      [ "Seeing: the describer", "md_docs_2LLM.html#seeing-the-describer", null ],
      [ "Drawing: the image generator", "md_docs_2LLM.html#drawing-the-image-generator", null ],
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
      [ "Notes", "md_docs_2MEMORY.html#notes-6", null ],
      [ "Retention", "md_docs_2MEMORY.html#retention", null ],
      [ "History import", "md_docs_2MEMORY.html#history-import", null ],
      [ "Personality", "md_docs_2MEMORY.html#personality", [
        [ "Human typos", "md_docs_2MEMORY.html#human-typos", null ]
      ] ],
      [ "Mood", "md_docs_2MEMORY.html#mood", null ],
      [ "Prompt", "md_docs_2MEMORY.html#prompt", [
        [ "Prompt budget", "md_docs_2MEMORY.html#prompt-budget", null ],
        [ "One reply per burst", "md_docs_2MEMORY.html#one-reply-per-burst", null ]
      ] ],
      [ "Recall", "md_docs_2MEMORY.html#recall", [
        [ "The embedding server", "md_docs_2MEMORY.html#the-embedding-server", null ],
        [ "Generation and search", "md_docs_2MEMORY.html#generation-and-search", null ],
        [ "Recall failures", "md_docs_2MEMORY.html#recall-failures", null ]
      ] ],
      [ "Facts", "md_docs_2MEMORY.html#facts", [
        [ "Extraction", "md_docs_2MEMORY.html#extraction", null ],
        [ "Prompt section", "md_docs_2MEMORY.html#prompt-section", null ]
      ] ],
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
    [ "MVP Contacts", "md_todo_2mvp__contacts.html", [
      [ "Goal", "md_todo_2mvp__contacts.html#goal", null ],
      [ "Scope", "md_todo_2mvp__contacts.html#scope", null ],
      [ "Modules", "md_todo_2mvp__contacts.html#modules-1", [
        [ "Contact manager", "md_todo_2mvp__contacts.html#contact-manager", null ],
        [ "Profile", "md_todo_2mvp__contacts.html#profile", null ],
        [ "Policy", "md_todo_2mvp__contacts.html#policy", null ]
      ] ],
      [ "Observability", "md_todo_2mvp__contacts.html#observability-2", null ],
      [ "Technical Decisions", "md_todo_2mvp__contacts.html#technical-decisions", null ],
      [ "Target Modules &amp; Interfaces", "md_todo_2mvp__contacts.html#target-modules--interfaces", null ],
      [ "Success Criteria", "md_todo_2mvp__contacts.html#success-criteria", null ]
    ] ],
    [ "MVP Groups", "md_todo_2mvp__groups.html", [
      [ "Goal", "md_todo_2mvp__groups.html#goal-1", null ],
      [ "Scope", "md_todo_2mvp__groups.html#scope-1", null ],
      [ "Modules", "md_todo_2mvp__groups.html#modules-2", [
        [ "Membership", "md_todo_2mvp__groups.html#membership", null ],
        [ "Member status", "md_todo_2mvp__groups.html#member-status", null ],
        [ "Answering in groups", "md_todo_2mvp__groups.html#answering-in-groups", null ]
      ] ],
      [ "Observability", "md_todo_2mvp__groups.html#observability-3", null ],
      [ "Technical Decisions", "md_todo_2mvp__groups.html#technical-decisions-1", null ],
      [ "Target Modules &amp; Interfaces", "md_todo_2mvp__groups.html#target-modules--interfaces-1", null ],
      [ "Success Criteria", "md_todo_2mvp__groups.html#success-criteria-1", null ]
    ] ],
    [ "MVP MCP", "md_todo_2mvp__mcp.html", [
      [ "Goal", "md_todo_2mvp__mcp.html#goal-2", null ],
      [ "Scope", "md_todo_2mvp__mcp.html#scope-2", null ],
      [ "Modules", "md_todo_2mvp__mcp.html#modules-3", [
        [ "Contract", "md_todo_2mvp__mcp.html#contract", null ],
        [ "Transports", "md_todo_2mvp__mcp.html#transports", null ],
        [ "Tools", "md_todo_2mvp__mcp.html#tools", null ]
      ] ],
      [ "Observability", "md_todo_2mvp__mcp.html#observability-4", null ],
      [ "Technical Decisions", "md_todo_2mvp__mcp.html#technical-decisions-2", null ],
      [ "Target Modules &amp; Interfaces", "md_todo_2mvp__mcp.html#target-modules--interfaces-2", null ],
      [ "Success Criteria", "md_todo_2mvp__mcp.html#success-criteria-2", null ]
    ] ],
    [ "MVP Messages", "md_todo_2mvp__messages.html", [
      [ "Goal", "md_todo_2mvp__messages.html#goal-3", null ],
      [ "Scope", "md_todo_2mvp__messages.html#scope-3", null ],
      [ "Modules", "md_todo_2mvp__messages.html#modules-4", [
        [ "Message operations", "md_todo_2mvp__messages.html#message-operations", null ],
        [ "File transfer", "md_todo_2mvp__messages.html#file-transfer", null ]
      ] ],
      [ "Observability", "md_todo_2mvp__messages.html#observability-5", null ],
      [ "Technical Decisions", "md_todo_2mvp__messages.html#technical-decisions-3", null ],
      [ "Target Modules &amp; Interfaces", "md_todo_2mvp__messages.html#target-modules--interfaces-3", null ],
      [ "Success Criteria", "md_todo_2mvp__messages.html#success-criteria-3", null ]
    ] ],
    [ "MVP Photos", "md_todo_2mvp__photos.html", [
      [ "Goal", "md_todo_2mvp__photos.html#goal-4", null ],
      [ "Scope", "md_todo_2mvp__photos.html#scope-4", null ],
      [ "Modules", "md_todo_2mvp__photos.html#modules-5", [
        [ "ComfyUI client", "md_todo_2mvp__photos.html#comfyui-client", null ],
        [ "Prompt and acceptance", "md_todo_2mvp__photos.html#prompt-and-acceptance", null ]
      ] ],
      [ "Observability", "md_todo_2mvp__photos.html#observability-6", null ],
      [ "Technical Decisions", "md_todo_2mvp__photos.html#technical-decisions-4", null ],
      [ "Target Modules &amp; Interfaces", "md_todo_2mvp__photos.html#target-modules--interfaces-4", null ],
      [ "Success Criteria", "md_todo_2mvp__photos.html#success-criteria-4", null ]
    ] ],
    [ "MVP Release", "md_todo_2mvp__release.html", [
      [ "Goal", "md_todo_2mvp__release.html#goal-5", null ],
      [ "Scope", "md_todo_2mvp__release.html#scope-5", null ],
      [ "Modules", "md_todo_2mvp__release.html#modules-6", [
        [ "Integration", "md_todo_2mvp__release.html#integration", null ],
        [ "Infrastructure", "md_todo_2mvp__release.html#infrastructure", null ],
        [ "Release", "md_todo_2mvp__release.html#release", null ]
      ] ],
      [ "Observability", "md_todo_2mvp__release.html#observability-7", null ],
      [ "Technical Decisions", "md_todo_2mvp__release.html#technical-decisions-5", null ],
      [ "Target Modules &amp; Interfaces", "md_todo_2mvp__release.html#target-modules--interfaces-5", null ],
      [ "Success Criteria", "md_todo_2mvp__release.html#success-criteria-5", null ]
    ] ],
    [ "MVP Voice", "md_todo_2mvp__voice.html", [
      [ "Goal", "md_todo_2mvp__voice.html#goal-6", null ],
      [ "Scope", "md_todo_2mvp__voice.html#scope-6", null ],
      [ "Modules", "md_todo_2mvp__voice.html#modules-7", [
        [ "Piper client", "md_todo_2mvp__voice.html#piper-client", null ],
        [ "Cache", "md_todo_2mvp__voice.html#cache", null ],
        [ "Delivery", "md_todo_2mvp__voice.html#delivery", null ]
      ] ],
      [ "Observability", "md_todo_2mvp__voice.html#observability-8", null ],
      [ "Technical Decisions", "md_todo_2mvp__voice.html#technical-decisions-6", null ],
      [ "Target Modules &amp; Interfaces", "md_todo_2mvp__voice.html#target-modules--interfaces-6", null ],
      [ "Success Criteria", "md_todo_2mvp__voice.html#success-criteria-6", null ]
    ] ],
    [ "MVP Web", "md_todo_2mvp__web.html", [
      [ "Goal", "md_todo_2mvp__web.html#goal-7", null ],
      [ "Scope", "md_todo_2mvp__web.html#scope-7", null ],
      [ "Modules", "md_todo_2mvp__web.html#modules-8", [
        [ "Ingestion", "md_todo_2mvp__web.html#ingestion", null ],
        [ "Prompt", "md_todo_2mvp__web.html#prompt-1", null ]
      ] ],
      [ "Observability", "md_todo_2mvp__web.html#observability-9", null ],
      [ "Technical Decisions", "md_todo_2mvp__web.html#technical-decisions-7", null ],
      [ "Target Modules &amp; Interfaces", "md_todo_2mvp__web.html#target-modules--interfaces-7", null ],
      [ "Success Criteria", "md_todo_2mvp__web.html#success-criteria-7", null ]
    ] ],
    [ "❤️ aw::smlq_sfw", "md_README.html", [
      [ "What it does", "md_README.html#what-it-does", null ],
      [ "Architecture", "md_README.html#architecture", null ],
      [ "Tech Stack", "md_README.html#tech-stack", null ],
      [ "Quick Start", "md_README.html#quick-start", null ],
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
        [ "[1.6.0] - 2026-12-11", "md_CHANGELOG.html#autotoc_md160---2026-12-11", [
          [ "Added", "md_CHANGELOG.html#added", null ],
          [ "Changed", "md_CHANGELOG.html#changed", null ],
          [ "Fixed", "md_CHANGELOG.html#fixed", null ]
        ] ],
        [ "[1.5.0] - 2026-12-10", "md_CHANGELOG.html#autotoc_md150---2026-12-10", [
          [ "Added", "md_CHANGELOG.html#added-1", null ],
          [ "Changed", "md_CHANGELOG.html#changed-1", null ],
          [ "Fixed", "md_CHANGELOG.html#fixed-1", null ]
        ] ],
        [ "[1.4.0] - 2026-12-09", "md_CHANGELOG.html#autotoc_md140---2026-12-09", [
          [ "Added", "md_CHANGELOG.html#added-2", null ],
          [ "Changed", "md_CHANGELOG.html#changed-2", null ],
          [ "Fixed", "md_CHANGELOG.html#fixed-2", null ]
        ] ],
        [ "[1.3.0] - 2026-12-07", "md_CHANGELOG.html#autotoc_md130---2026-12-07", [
          [ "Added", "md_CHANGELOG.html#added-3", null ],
          [ "Changed", "md_CHANGELOG.html#changed-3", null ],
          [ "Fixed", "md_CHANGELOG.html#fixed-3", null ]
        ] ],
        [ "[1.2.0] - 2026-12-06", "md_CHANGELOG.html#autotoc_md120---2026-12-06", [
          [ "Added", "md_CHANGELOG.html#added-4", null ],
          [ "Changed", "md_CHANGELOG.html#changed-4", null ],
          [ "Fixed", "md_CHANGELOG.html#fixed-4", null ]
        ] ],
        [ "[1.1.0] - 2026-12-06", "md_CHANGELOG.html#autotoc_md110---2026-12-06", [
          [ "Added", "md_CHANGELOG.html#added-5", null ],
          [ "Changed", "md_CHANGELOG.html#changed-5", null ],
          [ "Fixed", "md_CHANGELOG.html#fixed-5", null ]
        ] ],
        [ "[1.0.0] - 2026-12-05", "md_CHANGELOG.html#autotoc_md100---2026-12-05", [
          [ "Breaking", "md_CHANGELOG.html#breaking", null ],
          [ "Added", "md_CHANGELOG.html#added-6", null ],
          [ "Changed", "md_CHANGELOG.html#changed-6", null ],
          [ "Fixed", "md_CHANGELOG.html#fixed-6", null ]
        ] ],
        [ "[0.0.9] - 2026-12-03", "md_CHANGELOG.html#autotoc_md009---2026-12-03", [
          [ "Changed", "md_CHANGELOG.html#changed-7", null ]
        ] ],
        [ "[0.0.8] - 2026-12-02", "md_CHANGELOG.html#autotoc_md008---2026-12-02", [
          [ "Changed", "md_CHANGELOG.html#changed-8", null ]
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
        [ "Variables", "namespacemembers_vars.html", null ],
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
"classaw_1_1smlq__sfw_1_1brain_1_1Handler.html#ade8f52bafd376ccfcc2109165228dccc",
"classaw_1_1smlq__sfw_1_1channel__tg_1_1PendingDownloads.html#acc0803942ea1904f786435402324e8b8",
"classaw_1_1smlq__sfw_1_1core_1_1Endpoint.html#a1350a07e65eefeffe625f79314056fa0",
"classaw_1_1smlq__sfw_1_1core_1_1channel_1_1IChannelQueries.html#a802fa7e392609d47703b29bdf6fa13b9",
"classaw_1_1smlq__sfw_1_1infra_1_1speech_1_1SpeechTranscriber.html#ac93b6b4ef0eca77f4a5a609b1f79a4aa",
"classaw_1_1smlq__sfw_1_1qr_1_1Grid.html#ad49736d1428107bcc08b049c3f91a6e9",
"classe2e_1_1E2eChannel.html#a7ef78b32e73caf95e36609afea4e8aea",
"database_8hpp.html",
"functions_t.html",
"md_README.html#license-1",
"md_todo_2mvp__groups.html#success-criteria-1",
"namespaceaw_1_1smlq__sfw_1_1brain.html#a95b5276efd5243c4f63d64cf87f378f2",
"namespaceaw_1_1smlq__sfw_1_1core.html#a22246923a312641513afc326e1514e96ac0874c72c2225e7de7fab5514da9ad62",
"namespaceaw_1_1smlq__sfw_1_1core.html#af61673b51fefec2e855365e0290e7898",
"namespaceaw_1_1smlq__sfw_1_1infra_1_1llm_1_1testing.html#a348456846fd66258d6d6635417c88422",
"namespacemembers_func_c.html",
"secret__string_8hpp_source.html",
"structTelegramConfig.html#abd889684940ecc6032628a8a082c9614",
"structaw_1_1smlq__sfw_1_1brain_1_1testing_1_1Gate.html",
"structaw_1_1smlq__sfw_1_1brain_1_1testing_1_1live_1_1Capture.html#a95bd5ce4119e218861f05877ed52c7a3",
"structaw_1_1smlq__sfw_1_1brain_1_1testing_1_1tooled_1_1ScriptedExecutor.html#a32b25d9818d3e9bead40decd93820297",
"structaw_1_1smlq__sfw_1_1core_1_1MediaConfig.html#ae3d714e4ed0b65ed00c2fb1e5d39e6a4",
"structaw_1_1smlq__sfw_1_1core_1_1channel_1_1Attachment.html#a68027ee5499dd5c49046a309a4926172",
"structaw_1_1smlq__sfw_1_1core_1_1media_1_1AudioRequest.html#a8c5107d5e2ad1b0e080055b1061f0de5",
"structaw_1_1smlq__sfw_1_1infra_1_1storage_1_1ExportContents.html#ab6172bd36519345e75cd738fa3a48103",
"structaw_1_1smlq__sfw_1_1telemetry_1_1Telemetry_1_1Impl.html#adc47300f47b965b66afc7929e2102fa1",
"structchannel__tg__test_1_1TelegramConfig.html",
"test__activity_8cpp.html#a14272160b24530dcc7b989bd923aa9ce",
"test__proactive__turn_8cpp_source.html",
"turn__trace__store_8hpp_source.html"
];

const SYNCONMSG = 'click to disable panel synchronization';
const SYNCOFFMSG = 'click to enable panel synchronization';
const LISTOFALLMEMBERS = 'List of all members';