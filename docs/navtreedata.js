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
    [ "Configuration", "md_docs_2CONFIGURATION.html", [
      [ "Files", "md_docs_2CONFIGURATION.html#files", null ],
      [ "Keys", "md_docs_2CONFIGURATION.html#keys", null ],
      [ "Validation", "md_docs_2CONFIGURATION.html#validation", null ],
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
      [ "Architecture rules", "md_docs_2DEVELOPMENT.html#architecture-rules", null ]
    ] ],
    [ "Docker Compose", "md_docs_2DOCKER.html", [
      [ "Compose services", "md_docs_2DOCKER.html#compose-services", null ],
      [ "Development and production Compose", "md_docs_2DOCKER.html#development-and-production-compose", null ],
      [ "Profiles", "md_docs_2DOCKER.html#profiles", null ],
      [ "Observability profile", "md_docs_2DOCKER.html#observability-profile", null ]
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
    [ "AI evals", "md_docs_2EVALS.html", [
      [ "What it runs", "md_docs_2EVALS.html#what-it-runs", null ],
      [ "The case format", "md_docs_2EVALS.html#the-case-format", null ],
      [ "Limits", "md_docs_2EVALS.html#limits", null ]
    ] ],
    [ "Fuzzing", "md_docs_2FUZZING.html", [
      [ "Targets", "md_docs_2FUZZING.html#targets", null ],
      [ "The preset", "md_docs_2FUZZING.html#the-preset", null ],
      [ "Running", "md_docs_2FUZZING.html#running", null ],
      [ "Adding a target", "md_docs_2FUZZING.html#adding-a-target", null ],
      [ "CI", "md_docs_2FUZZING.html#ci", null ]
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
      [ "Health endpoint", "md_docs_2RUNTIME.html#health-endpoint", null ],
      [ "Startup and shutdown", "md_docs_2RUNTIME.html#startup-and-shutdown", null ],
      [ "Live reload", "md_docs_2RUNTIME.html#live-reload", null ]
    ] ],
    [ "MVP Contacts", "md_todo_2mvp__contacts.html", [
      [ "Goal", "md_todo_2mvp__contacts.html#goal", null ],
      [ "Scope", "md_todo_2mvp__contacts.html#scope", null ],
      [ "Modules", "md_todo_2mvp__contacts.html#modules", [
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
      [ "Modules", "md_todo_2mvp__groups.html#modules-1", [
        [ "Membership", "md_todo_2mvp__groups.html#membership", null ],
        [ "Member status", "md_todo_2mvp__groups.html#member-status", null ],
        [ "Answering in groups", "md_todo_2mvp__groups.html#answering-in-groups", null ]
      ] ],
      [ "Observability", "md_todo_2mvp__groups.html#observability-3", null ],
      [ "Technical Decisions", "md_todo_2mvp__groups.html#technical-decisions-1", null ],
      [ "Target Modules &amp; Interfaces", "md_todo_2mvp__groups.html#target-modules--interfaces-1", null ],
      [ "Success Criteria", "md_todo_2mvp__groups.html#success-criteria-1", null ]
    ] ],
    [ "MVP Hearing", "md_todo_2mvp__hearing.html", [
      [ "Goal", "md_todo_2mvp__hearing.html#goal-2", null ],
      [ "Scope", "md_todo_2mvp__hearing.html#scope-2", null ],
      [ "Modules", "md_todo_2mvp__hearing.html#modules-2", [
        [ "Channel", "md_todo_2mvp__hearing.html#channel", null ],
        [ "Transcription", "md_todo_2mvp__hearing.html#transcription", null ],
        [ "Prompt", "md_todo_2mvp__hearing.html#prompt-1", null ]
      ] ],
      [ "Observability", "md_todo_2mvp__hearing.html#observability-4", null ],
      [ "Technical Decisions", "md_todo_2mvp__hearing.html#technical-decisions-2", null ],
      [ "Target Modules &amp; Interfaces", "md_todo_2mvp__hearing.html#target-modules--interfaces-2", null ],
      [ "Success Criteria", "md_todo_2mvp__hearing.html#success-criteria-2", null ]
    ] ],
    [ "MVP Live replies", "md_todo_2mvp__live__replies.html", [
      [ "Goal", "md_todo_2mvp__live__replies.html#goal-3", null ],
      [ "Scope", "md_todo_2mvp__live__replies.html#scope-3", null ],
      [ "Modules", "md_todo_2mvp__live__replies.html#modules-3", [
        [ "Streaming transport", "md_todo_2mvp__live__replies.html#streaming-transport", null ],
        [ "Chunking and delivery", "md_todo_2mvp__live__replies.html#chunking-and-delivery", null ]
      ] ],
      [ "Observability", "md_todo_2mvp__live__replies.html#observability-5", null ],
      [ "Technical Decisions", "md_todo_2mvp__live__replies.html#technical-decisions-3", null ],
      [ "Target Modules &amp; Interfaces", "md_todo_2mvp__live__replies.html#target-modules--interfaces-3", null ],
      [ "Success Criteria", "md_todo_2mvp__live__replies.html#success-criteria-3", null ]
    ] ],
    [ "MVP MCP", "md_todo_2mvp__mcp.html", [
      [ "Goal", "md_todo_2mvp__mcp.html#goal-4", null ],
      [ "Scope", "md_todo_2mvp__mcp.html#scope-4", null ],
      [ "Modules", "md_todo_2mvp__mcp.html#modules-4", [
        [ "Contract", "md_todo_2mvp__mcp.html#contract", null ],
        [ "Transports", "md_todo_2mvp__mcp.html#transports", null ],
        [ "Tools", "md_todo_2mvp__mcp.html#tools", null ]
      ] ],
      [ "Observability", "md_todo_2mvp__mcp.html#observability-6", null ],
      [ "Technical Decisions", "md_todo_2mvp__mcp.html#technical-decisions-4", null ],
      [ "Target Modules &amp; Interfaces", "md_todo_2mvp__mcp.html#target-modules--interfaces-4", null ],
      [ "Success Criteria", "md_todo_2mvp__mcp.html#success-criteria-4", null ]
    ] ],
    [ "MVP Messages", "md_todo_2mvp__messages.html", [
      [ "Goal", "md_todo_2mvp__messages.html#goal-5", null ],
      [ "Scope", "md_todo_2mvp__messages.html#scope-5", null ],
      [ "Modules", "md_todo_2mvp__messages.html#modules-5", [
        [ "Message operations", "md_todo_2mvp__messages.html#message-operations", null ],
        [ "File transfer", "md_todo_2mvp__messages.html#file-transfer", null ]
      ] ],
      [ "Observability", "md_todo_2mvp__messages.html#observability-7", null ],
      [ "Technical Decisions", "md_todo_2mvp__messages.html#technical-decisions-5", null ],
      [ "Target Modules &amp; Interfaces", "md_todo_2mvp__messages.html#target-modules--interfaces-5", null ],
      [ "Success Criteria", "md_todo_2mvp__messages.html#success-criteria-5", null ]
    ] ],
    [ "MVP Photos", "md_todo_2mvp__photos.html", [
      [ "Goal", "md_todo_2mvp__photos.html#goal-6", null ],
      [ "Scope", "md_todo_2mvp__photos.html#scope-6", null ],
      [ "Modules", "md_todo_2mvp__photos.html#modules-6", [
        [ "ComfyUI client", "md_todo_2mvp__photos.html#comfyui-client", null ],
        [ "Prompt and acceptance", "md_todo_2mvp__photos.html#prompt-and-acceptance", null ]
      ] ],
      [ "Observability", "md_todo_2mvp__photos.html#observability-8", null ],
      [ "Technical Decisions", "md_todo_2mvp__photos.html#technical-decisions-6", null ],
      [ "Target Modules &amp; Interfaces", "md_todo_2mvp__photos.html#target-modules--interfaces-6", null ],
      [ "Success Criteria", "md_todo_2mvp__photos.html#success-criteria-6", null ]
    ] ],
    [ "MVP Release", "md_todo_2mvp__release.html", [
      [ "Goal", "md_todo_2mvp__release.html#goal-7", null ],
      [ "Scope", "md_todo_2mvp__release.html#scope-7", null ],
      [ "Modules", "md_todo_2mvp__release.html#modules-7", [
        [ "Integration", "md_todo_2mvp__release.html#integration", null ],
        [ "Infrastructure", "md_todo_2mvp__release.html#infrastructure", null ],
        [ "Release", "md_todo_2mvp__release.html#release", null ]
      ] ],
      [ "Observability", "md_todo_2mvp__release.html#observability-9", null ],
      [ "Technical Decisions", "md_todo_2mvp__release.html#technical-decisions-7", null ],
      [ "Target Modules &amp; Interfaces", "md_todo_2mvp__release.html#target-modules--interfaces-7", null ],
      [ "Success Criteria", "md_todo_2mvp__release.html#success-criteria-7", null ]
    ] ],
    [ "MVP Seeing", "md_todo_2mvp__seeing.html", [
      [ "Goal", "md_todo_2mvp__seeing.html#goal-8", null ],
      [ "Scope", "md_todo_2mvp__seeing.html#scope-8", null ],
      [ "Modules", "md_todo_2mvp__seeing.html#modules-8", [
        [ "Channel", "md_todo_2mvp__seeing.html#channel-1", null ],
        [ "Description", "md_todo_2mvp__seeing.html#description", null ],
        [ "Prompt", "md_todo_2mvp__seeing.html#prompt-2", null ]
      ] ],
      [ "Observability", "md_todo_2mvp__seeing.html#observability-10", null ],
      [ "Technical Decisions", "md_todo_2mvp__seeing.html#technical-decisions-8", null ],
      [ "Target Modules &amp; Interfaces", "md_todo_2mvp__seeing.html#target-modules--interfaces-8", null ],
      [ "Success Criteria", "md_todo_2mvp__seeing.html#success-criteria-8", null ]
    ] ],
    [ "MVP Tools", "md_todo_2mvp__tools.html", [
      [ "Goal", "md_todo_2mvp__tools.html#goal-9", null ],
      [ "Scope", "md_todo_2mvp__tools.html#scope-9", null ],
      [ "Modules", "md_todo_2mvp__tools.html#modules-9", [
        [ "Tool contract", "md_todo_2mvp__tools.html#tool-contract", null ],
        [ "Loop", "md_todo_2mvp__tools.html#loop", null ],
        [ "Channel queries", "md_todo_2mvp__tools.html#channel-queries", null ],
        [ "Tools v1", "md_todo_2mvp__tools.html#tools-v1", null ],
        [ "Tool retrieval", "md_todo_2mvp__tools.html#tool-retrieval", null ],
        [ "Notes", "md_todo_2mvp__tools.html#notes", null ]
      ] ],
      [ "Observability", "md_todo_2mvp__tools.html#observability-11", null ],
      [ "Technical Decisions", "md_todo_2mvp__tools.html#technical-decisions-9", null ],
      [ "Target Modules &amp; Interfaces", "md_todo_2mvp__tools.html#target-modules--interfaces-9", null ],
      [ "Success Criteria", "md_todo_2mvp__tools.html#success-criteria-9", null ]
    ] ],
    [ "MVP Voice", "md_todo_2mvp__voice.html", [
      [ "Goal", "md_todo_2mvp__voice.html#goal-10", null ],
      [ "Scope", "md_todo_2mvp__voice.html#scope-10", null ],
      [ "Modules", "md_todo_2mvp__voice.html#modules-10", [
        [ "Piper client", "md_todo_2mvp__voice.html#piper-client", null ],
        [ "Cache", "md_todo_2mvp__voice.html#cache", null ],
        [ "Delivery", "md_todo_2mvp__voice.html#delivery", null ]
      ] ],
      [ "Observability", "md_todo_2mvp__voice.html#observability-12", null ],
      [ "Technical Decisions", "md_todo_2mvp__voice.html#technical-decisions-10", null ],
      [ "Target Modules &amp; Interfaces", "md_todo_2mvp__voice.html#target-modules--interfaces-10", null ],
      [ "Success Criteria", "md_todo_2mvp__voice.html#success-criteria-10", null ]
    ] ],
    [ "MVP Web", "md_todo_2mvp__web.html", [
      [ "Goal", "md_todo_2mvp__web.html#goal-11", null ],
      [ "Scope", "md_todo_2mvp__web.html#scope-11", null ],
      [ "Modules", "md_todo_2mvp__web.html#modules-11", [
        [ "Ingestion", "md_todo_2mvp__web.html#ingestion", null ],
        [ "Prompt", "md_todo_2mvp__web.html#prompt-3", null ]
      ] ],
      [ "Observability", "md_todo_2mvp__web.html#observability-13", null ],
      [ "Technical Decisions", "md_todo_2mvp__web.html#technical-decisions-11", null ],
      [ "Target Modules &amp; Interfaces", "md_todo_2mvp__web.html#target-modules--interfaces-11", null ],
      [ "Success Criteria", "md_todo_2mvp__web.html#success-criteria-11", null ]
    ] ],
    [ "AGENTS.md", "md_AGENTS.html", [
      [ "Start here", "md_AGENTS.html#start-here", null ],
      [ "Repository layout", "md_AGENTS.html#repository-layout", null ],
      [ "Repository access boundaries", "md_AGENTS.html#repository-access-boundaries", null ],
      [ "Commands", "md_AGENTS.html#commands", null ],
      [ "Task loop", "md_AGENTS.html#task-loop", null ],
      [ "Non-negotiable rules", "md_AGENTS.html#non-negotiable-rules", null ],
      [ "Domain rules", "md_AGENTS.html#domain-rules-1", null ],
      [ "Comments", "md_AGENTS.html#comments-1", null ],
      [ "Testing", "md_AGENTS.html#testing-1", null ]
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
        [ "[1.5.0] - 2026-12-10", "md_CHANGELOG.html#autotoc_md150---2026-12-10", [
          [ "Added", "md_CHANGELOG.html#added", null ],
          [ "Changed", "md_CHANGELOG.html#changed", null ],
          [ "Fixed", "md_CHANGELOG.html#fixed", null ]
        ] ],
        [ "[1.4.0] - 2026-12-09", "md_CHANGELOG.html#autotoc_md140---2026-12-09", [
          [ "Added", "md_CHANGELOG.html#added-1", null ],
          [ "Changed", "md_CHANGELOG.html#changed-1", null ],
          [ "Fixed", "md_CHANGELOG.html#fixed-1", null ]
        ] ],
        [ "[1.3.0] - 2026-12-07", "md_CHANGELOG.html#autotoc_md130---2026-12-07", [
          [ "Added", "md_CHANGELOG.html#added-2", null ],
          [ "Changed", "md_CHANGELOG.html#changed-2", null ],
          [ "Fixed", "md_CHANGELOG.html#fixed-2", null ]
        ] ],
        [ "[1.2.0] - 2026-12-06", "md_CHANGELOG.html#autotoc_md120---2026-12-06", [
          [ "Added", "md_CHANGELOG.html#added-3", null ],
          [ "Changed", "md_CHANGELOG.html#changed-3", null ],
          [ "Fixed", "md_CHANGELOG.html#fixed-3", null ]
        ] ],
        [ "[1.1.0] - 2026-12-06", "md_CHANGELOG.html#autotoc_md110---2026-12-06", [
          [ "Added", "md_CHANGELOG.html#added-4", null ],
          [ "Changed", "md_CHANGELOG.html#changed-4", null ],
          [ "Fixed", "md_CHANGELOG.html#fixed-4", null ]
        ] ],
        [ "[1.0.0] - 2026-12-05", "md_CHANGELOG.html#autotoc_md100---2026-12-05", [
          [ "Breaking", "md_CHANGELOG.html#breaking", null ],
          [ "Added", "md_CHANGELOG.html#added-5", null ],
          [ "Changed", "md_CHANGELOG.html#changed-5", null ],
          [ "Fixed", "md_CHANGELOG.html#fixed-5", null ]
        ] ],
        [ "[0.0.9] - 2026-12-03", "md_CHANGELOG.html#autotoc_md009---2026-12-03", [
          [ "Changed", "md_CHANGELOG.html#changed-6", null ]
        ] ],
        [ "[0.0.8] - 2026-12-02", "md_CHANGELOG.html#autotoc_md008---2026-12-02", [
          [ "Changed", "md_CHANGELOG.html#changed-7", null ]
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
"classaw_1_1smlq__sfw_1_1brain_1_1IActivityEngine.html#ae2da2d11e0a14740d95f05d3d11c075a",
"classaw_1_1smlq__sfw_1_1channel__tg_1_1PendingQueries.html#af99b81b92124abcceeb716fe888d302d",
"classaw_1_1smlq__sfw_1_1core_1_1IMemoryStore.html#a5e6b6f3d2174f5e0949ff1e2703b52db",
"classaw_1_1smlq__sfw_1_1infra_1_1speech_1_1SpeechTranscriber.html#ac93b6b4ef0eca77f4a5a609b1f79a4aa",
"classaw_1_1smlq__sfw_1_1telemetry_1_1HealthState.html",
"config_8local-docker_8json_8example_source.html",
"functions_func_e.html",
"md_docs_2CODING__CONVENTIONS.html#error-handling",
"md_tools_2ComfyUI_2character__spec.html#character-specification-samantha-lambarquni",
"namespaceaw_1_1smlq__sfw_1_1channel__tg.html#a53f6c9602fe2874767a170fccd053645ae0ab074e8104870583f417cbd8afa027",
"namespaceaw_1_1smlq__sfw_1_1core.html#ae1b85e86dd0fd4747486e863772ad2eda20f38af3a966c204c201eaed1d8e904e",
"namespaceaw_1_1smlq__sfw_1_1qr.html#abe8343e6ed4f0a4ea90ce79732d1cdb2",
"proactive_8cpp.html",
"structSetReactionCommand.html#a986972e63f4d5904a7e8000a00d423f0",
"structaw_1_1smlq__sfw_1_1brain_1_1testing_1_1NullMemoryStore.html#a1120dab134b5a6d47d9fea38ec82feda",
"structaw_1_1smlq__sfw_1_1channel__tg_1_1RequestTracker_1_1Registration.html#a749e143c1404f0bbd7d29a6a6946fc8a",
"structaw_1_1smlq__sfw_1_1core_1_1TelegramConfig.html#a76c4ea54354fdd48e29ba211c10a873f",
"structaw_1_1smlq__sfw_1_1core_1_1events_1_1ProactiveIntentEvent.html#a11a8466090cb05906e6b6dbbd23b2399",
"structaw_1_1smlq__sfw_1_1platform_1_1LocalCalendar.html",
"structchannel__tg__test_1_1Fixture.html#acbcd7132b009d54d7cbf30632a11bff9",
"test__deferred_8cpp.html#aabcaa454b56c668054f09fb5d90a1102",
"test__request__tracker_8cpp.html#aa08ac48daf6f57211cb702c1dee78fde"
];

const SYNCONMSG = 'click to disable panel synchronization';
const SYNCOFFMSG = 'click to enable panel synchronization';
const LISTOFALLMEMBERS = 'List of all members';