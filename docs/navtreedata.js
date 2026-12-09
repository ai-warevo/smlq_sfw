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
      [ "Keys", "md_docs_2CONFIGURATION.html#keys", null ],
      [ "Validation", "md_docs_2CONFIGURATION.html#validation", null ],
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
    [ "Running locally", "md_docs_2LOCAL.html", [
      [ "From source, on the host", "md_docs_2LOCAL.html#from-source-on-the-host", null ],
      [ "The development container", "md_docs_2LOCAL.html#the-development-container", null ],
      [ "One service alone, for running the bot on the host", "md_docs_2LOCAL.html#one-service-alone-for-running-the-bot-on-the-host", null ],
      [ "Test double for HTTP services", "md_docs_2LOCAL.html#test-double-for-http-services", null ]
    ] ],
    [ "Memory", "md_docs_2MEMORY.html", [
      [ "The database", "md_docs_2MEMORY.html#the-database", null ],
      [ "Schema", "md_docs_2MEMORY.html#schema", null ],
      [ "Retention", "md_docs_2MEMORY.html#retention", null ],
      [ "Prompt", "md_docs_2MEMORY.html#prompt", [
        [ "Prompt budget", "md_docs_2MEMORY.html#prompt-budget", null ],
        [ "One reply per burst", "md_docs_2MEMORY.html#one-reply-per-burst", null ]
      ] ],
      [ "Failures", "md_docs_2MEMORY.html#failures", null ],
      [ "Observability", "md_docs_2MEMORY.html#observability-1", null ],
      [ "Tests", "md_docs_2MEMORY.html#tests", null ]
    ] ],
    [ "smlq_sfw Roadmap", "md_docs_2ROADMAP.html", [
      [ "Delivered", "md_docs_2ROADMAP.html#delivered", null ],
      [ "Planned phases", "md_docs_2ROADMAP.html#planned-phases", null ],
      [ "How the tree grows", "md_docs_2ROADMAP.html#how-the-tree-grows", null ],
      [ "Beyond the plans", "md_docs_2ROADMAP.html#beyond-the-plans", null ],
      [ "Nothing lands ahead of its phase", "md_docs_2ROADMAP.html#nothing-lands-ahead-of-its-phase", null ]
    ] ],
    [ "Runtime", "md_docs_2RUNTIME.html", [
      [ "Command line", "md_docs_2RUNTIME.html#command-line", null ],
      [ "Exit codes", "md_docs_2RUNTIME.html#exit-codes", null ],
      [ "Health endpoint", "md_docs_2RUNTIME.html#health-endpoint", null ]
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
    [ "MVP Facts", "md_todo_2mvp__facts.html", [
      [ "Goal", "md_todo_2mvp__facts.html#goal-1", null ],
      [ "Scope", "md_todo_2mvp__facts.html#scope-1", null ],
      [ "Modules", "md_todo_2mvp__facts.html#modules-1", [
        [ "Fact store", "md_todo_2mvp__facts.html#fact-store", null ],
        [ "Extraction", "md_todo_2mvp__facts.html#extraction", null ],
        [ "Prompt", "md_todo_2mvp__facts.html#prompt-1", null ]
      ] ],
      [ "Observability", "md_todo_2mvp__facts.html#observability-3", null ],
      [ "Technical Decisions", "md_todo_2mvp__facts.html#technical-decisions-1", null ],
      [ "Target Modules &amp; Interfaces", "md_todo_2mvp__facts.html#target-modules--interfaces-1", null ],
      [ "Schema", "md_todo_2mvp__facts.html#schema-1", null ],
      [ "Success Criteria", "md_todo_2mvp__facts.html#success-criteria-1", null ]
    ] ],
    [ "MVP Groups", "md_todo_2mvp__groups.html", [
      [ "Goal", "md_todo_2mvp__groups.html#goal-2", null ],
      [ "Scope", "md_todo_2mvp__groups.html#scope-2", null ],
      [ "Modules", "md_todo_2mvp__groups.html#modules-2", [
        [ "Membership", "md_todo_2mvp__groups.html#membership", null ],
        [ "Member status", "md_todo_2mvp__groups.html#member-status", null ],
        [ "Answering in groups", "md_todo_2mvp__groups.html#answering-in-groups", null ]
      ] ],
      [ "Observability", "md_todo_2mvp__groups.html#observability-4", null ],
      [ "Technical Decisions", "md_todo_2mvp__groups.html#technical-decisions-2", null ],
      [ "Target Modules &amp; Interfaces", "md_todo_2mvp__groups.html#target-modules--interfaces-2", null ],
      [ "Success Criteria", "md_todo_2mvp__groups.html#success-criteria-2", null ]
    ] ],
    [ "MVP Hearing", "md_todo_2mvp__hearing.html", [
      [ "Goal", "md_todo_2mvp__hearing.html#goal-3", null ],
      [ "Scope", "md_todo_2mvp__hearing.html#scope-3", null ],
      [ "Modules", "md_todo_2mvp__hearing.html#modules-3", [
        [ "Channel", "md_todo_2mvp__hearing.html#channel", null ],
        [ "Transcription", "md_todo_2mvp__hearing.html#transcription", null ],
        [ "Prompt", "md_todo_2mvp__hearing.html#prompt-2", null ]
      ] ],
      [ "Observability", "md_todo_2mvp__hearing.html#observability-5", null ],
      [ "Technical Decisions", "md_todo_2mvp__hearing.html#technical-decisions-3", null ],
      [ "Target Modules &amp; Interfaces", "md_todo_2mvp__hearing.html#target-modules--interfaces-3", null ],
      [ "Success Criteria", "md_todo_2mvp__hearing.html#success-criteria-3", null ]
    ] ],
    [ "MVP History import", "md_todo_2mvp__history__import.html", [
      [ "Goal", "md_todo_2mvp__history__import.html#goal-4", null ],
      [ "Scope", "md_todo_2mvp__history__import.html#scope-4", null ],
      [ "Modules", "md_todo_2mvp__history__import.html#modules-4", [
        [ "Importer", "md_todo_2mvp__history__import.html#importer", null ]
      ] ],
      [ "Observability", "md_todo_2mvp__history__import.html#observability-6", null ],
      [ "Technical Decisions", "md_todo_2mvp__history__import.html#technical-decisions-4", null ],
      [ "Target Modules &amp; Interfaces", "md_todo_2mvp__history__import.html#target-modules--interfaces-4", null ],
      [ "Schema", "md_todo_2mvp__history__import.html#schema-2", null ],
      [ "Success Criteria", "md_todo_2mvp__history__import.html#success-criteria-4", null ]
    ] ],
    [ "MVP Initiative", "md_todo_2mvp__initiative.html", [
      [ "Goal", "md_todo_2mvp__initiative.html#goal-5", null ],
      [ "Scope", "md_todo_2mvp__initiative.html#scope-5", null ],
      [ "Modules", "md_todo_2mvp__initiative.html#modules-5", [
        [ "Proactive engine", "md_todo_2mvp__initiative.html#proactive-engine", null ],
        [ "Brain", "md_todo_2mvp__initiative.html#brain", null ]
      ] ],
      [ "Observability", "md_todo_2mvp__initiative.html#observability-7", null ],
      [ "Technical Decisions", "md_todo_2mvp__initiative.html#technical-decisions-5", null ],
      [ "Target Modules &amp; Interfaces", "md_todo_2mvp__initiative.html#target-modules--interfaces-5", null ],
      [ "Success Criteria", "md_todo_2mvp__initiative.html#success-criteria-5", null ]
    ] ],
    [ "MVP Live replies", "md_todo_2mvp__live__replies.html", [
      [ "Goal", "md_todo_2mvp__live__replies.html#goal-6", null ],
      [ "Scope", "md_todo_2mvp__live__replies.html#scope-6", null ],
      [ "Modules", "md_todo_2mvp__live__replies.html#modules-6", [
        [ "Streaming transport", "md_todo_2mvp__live__replies.html#streaming-transport", null ],
        [ "Provisional edits", "md_todo_2mvp__live__replies.html#provisional-edits", null ]
      ] ],
      [ "Observability", "md_todo_2mvp__live__replies.html#observability-8", null ],
      [ "Technical Decisions", "md_todo_2mvp__live__replies.html#technical-decisions-6", null ],
      [ "Target Modules &amp; Interfaces", "md_todo_2mvp__live__replies.html#target-modules--interfaces-6", null ],
      [ "Success Criteria", "md_todo_2mvp__live__replies.html#success-criteria-6", null ]
    ] ],
    [ "MVP Messages", "md_todo_2mvp__messages.html", [
      [ "Goal", "md_todo_2mvp__messages.html#goal-7", null ],
      [ "Scope", "md_todo_2mvp__messages.html#scope-7", null ],
      [ "Modules", "md_todo_2mvp__messages.html#modules-7", [
        [ "Message operations", "md_todo_2mvp__messages.html#message-operations", null ],
        [ "File transfer", "md_todo_2mvp__messages.html#file-transfer", null ]
      ] ],
      [ "Observability", "md_todo_2mvp__messages.html#observability-9", null ],
      [ "Technical Decisions", "md_todo_2mvp__messages.html#technical-decisions-7", null ],
      [ "Target Modules &amp; Interfaces", "md_todo_2mvp__messages.html#target-modules--interfaces-7", null ],
      [ "Success Criteria", "md_todo_2mvp__messages.html#success-criteria-7", null ]
    ] ],
    [ "MVP Mood", "md_todo_2mvp__mood.html", [
      [ "Goal", "md_todo_2mvp__mood.html#goal-8", null ],
      [ "Scope", "md_todo_2mvp__mood.html#scope-8", null ],
      [ "Modules", "md_todo_2mvp__mood.html#modules-8", [
        [ "Mood engine", "md_todo_2mvp__mood.html#mood-engine", null ],
        [ "Prompt", "md_todo_2mvp__mood.html#prompt-3", null ]
      ] ],
      [ "Observability", "md_todo_2mvp__mood.html#observability-10", null ],
      [ "Technical Decisions", "md_todo_2mvp__mood.html#technical-decisions-8", null ],
      [ "Target Modules &amp; Interfaces", "md_todo_2mvp__mood.html#target-modules--interfaces-8", null ],
      [ "Schema", "md_todo_2mvp__mood.html#schema-3", null ],
      [ "Success Criteria", "md_todo_2mvp__mood.html#success-criteria-8", null ]
    ] ],
    [ "MVP Personality", "md_todo_2mvp__personality.html", [
      [ "Goal", "md_todo_2mvp__personality.html#goal-9", null ],
      [ "Scope", "md_todo_2mvp__personality.html#scope-9", null ],
      [ "Modules", "md_todo_2mvp__personality.html#modules-9", [
        [ "Personality profile", "md_todo_2mvp__personality.html#personality-profile", null ],
        [ "Prompt", "md_todo_2mvp__personality.html#prompt-4", null ],
        [ "Human typos", "md_todo_2mvp__personality.html#human-typos", null ]
      ] ],
      [ "Observability", "md_todo_2mvp__personality.html#observability-11", null ],
      [ "Technical Decisions", "md_todo_2mvp__personality.html#technical-decisions-9", null ],
      [ "Target Modules &amp; Interfaces", "md_todo_2mvp__personality.html#target-modules--interfaces-9", null ],
      [ "Schema", "md_todo_2mvp__personality.html#schema-4", null ],
      [ "Success Criteria", "md_todo_2mvp__personality.html#success-criteria-9", null ]
    ] ],
    [ "MVP Photos", "md_todo_2mvp__photos.html", [
      [ "Goal", "md_todo_2mvp__photos.html#goal-10", null ],
      [ "Scope", "md_todo_2mvp__photos.html#scope-10", null ],
      [ "Modules", "md_todo_2mvp__photos.html#modules-10", [
        [ "ComfyUI client", "md_todo_2mvp__photos.html#comfyui-client", null ],
        [ "Prompt and acceptance", "md_todo_2mvp__photos.html#prompt-and-acceptance", null ]
      ] ],
      [ "Observability", "md_todo_2mvp__photos.html#observability-12", null ],
      [ "Technical Decisions", "md_todo_2mvp__photos.html#technical-decisions-10", null ],
      [ "Target Modules &amp; Interfaces", "md_todo_2mvp__photos.html#target-modules--interfaces-10", null ],
      [ "Success Criteria", "md_todo_2mvp__photos.html#success-criteria-10", null ]
    ] ],
    [ "MVP Recall", "md_todo_2mvp__recall.html", [
      [ "Goal", "md_todo_2mvp__recall.html#goal-11", null ],
      [ "Scope", "md_todo_2mvp__recall.html#scope-11", null ],
      [ "Modules", "md_todo_2mvp__recall.html#modules-11", [
        [ "Embeddings", "md_todo_2mvp__recall.html#embeddings", null ],
        [ "Semantic router", "md_todo_2mvp__recall.html#semantic-router", null ],
        [ "Prompt", "md_todo_2mvp__recall.html#prompt-5", null ]
      ] ],
      [ "Observability", "md_todo_2mvp__recall.html#observability-13", null ],
      [ "Technical Decisions", "md_todo_2mvp__recall.html#technical-decisions-11", null ],
      [ "Target Modules &amp; Interfaces", "md_todo_2mvp__recall.html#target-modules--interfaces-11", null ],
      [ "Schema", "md_todo_2mvp__recall.html#schema-5", null ],
      [ "Success Criteria", "md_todo_2mvp__recall.html#success-criteria-11", null ]
    ] ],
    [ "MVP Release", "md_todo_2mvp__release.html", [
      [ "Goal", "md_todo_2mvp__release.html#goal-12", null ],
      [ "Scope", "md_todo_2mvp__release.html#scope-12", null ],
      [ "Modules", "md_todo_2mvp__release.html#modules-12", [
        [ "Integration", "md_todo_2mvp__release.html#integration", null ],
        [ "Infrastructure", "md_todo_2mvp__release.html#infrastructure", null ],
        [ "Release", "md_todo_2mvp__release.html#release", null ]
      ] ],
      [ "Observability", "md_todo_2mvp__release.html#observability-14", null ],
      [ "Technical Decisions", "md_todo_2mvp__release.html#technical-decisions-12", null ],
      [ "Target Modules &amp; Interfaces", "md_todo_2mvp__release.html#target-modules--interfaces-12", null ],
      [ "Success Criteria", "md_todo_2mvp__release.html#success-criteria-12", null ]
    ] ],
    [ "MVP Live reload", "md_todo_2mvp__reload.html", [
      [ "Goal", "md_todo_2mvp__reload.html#goal-13", null ],
      [ "Scope", "md_todo_2mvp__reload.html#scope-13", null ],
      [ "Modules", "md_todo_2mvp__reload.html#modules-13", [
        [ "Watcher", "md_todo_2mvp__reload.html#watcher", null ],
        [ "Reload", "md_todo_2mvp__reload.html#reload", null ]
      ] ],
      [ "Observability", "md_todo_2mvp__reload.html#observability-15", null ],
      [ "Technical Decisions", "md_todo_2mvp__reload.html#technical-decisions-13", null ],
      [ "Target Modules &amp; Interfaces", "md_todo_2mvp__reload.html#target-modules--interfaces-13", null ],
      [ "Success Criteria", "md_todo_2mvp__reload.html#success-criteria-13", null ]
    ] ],
    [ "MVP Seeing", "md_todo_2mvp__seeing.html", [
      [ "Goal", "md_todo_2mvp__seeing.html#goal-14", null ],
      [ "Scope", "md_todo_2mvp__seeing.html#scope-14", null ],
      [ "Modules", "md_todo_2mvp__seeing.html#modules-14", [
        [ "Channel", "md_todo_2mvp__seeing.html#channel-1", null ],
        [ "Description", "md_todo_2mvp__seeing.html#description", null ],
        [ "Prompt", "md_todo_2mvp__seeing.html#prompt-6", null ]
      ] ],
      [ "Observability", "md_todo_2mvp__seeing.html#observability-16", null ],
      [ "Technical Decisions", "md_todo_2mvp__seeing.html#technical-decisions-14", null ],
      [ "Target Modules &amp; Interfaces", "md_todo_2mvp__seeing.html#target-modules--interfaces-14", null ],
      [ "Success Criteria", "md_todo_2mvp__seeing.html#success-criteria-14", null ]
    ] ],
    [ "MVP Tools", "md_todo_2mvp__tools.html", [
      [ "Goal", "md_todo_2mvp__tools.html#goal-15", null ],
      [ "Scope", "md_todo_2mvp__tools.html#scope-15", null ],
      [ "Modules", "md_todo_2mvp__tools.html#modules-15", [
        [ "Tool contract", "md_todo_2mvp__tools.html#tool-contract", null ],
        [ "Loop", "md_todo_2mvp__tools.html#loop", null ],
        [ "Channel queries", "md_todo_2mvp__tools.html#channel-queries", null ],
        [ "Tools v1", "md_todo_2mvp__tools.html#tools-v1", null ]
      ] ],
      [ "Observability", "md_todo_2mvp__tools.html#observability-17", null ],
      [ "Technical Decisions", "md_todo_2mvp__tools.html#technical-decisions-15", null ],
      [ "Target Modules &amp; Interfaces", "md_todo_2mvp__tools.html#target-modules--interfaces-15", null ],
      [ "Success Criteria", "md_todo_2mvp__tools.html#success-criteria-15", null ]
    ] ],
    [ "MVP Voice", "md_todo_2mvp__voice.html", [
      [ "Goal", "md_todo_2mvp__voice.html#goal-16", null ],
      [ "Scope", "md_todo_2mvp__voice.html#scope-16", null ],
      [ "Modules", "md_todo_2mvp__voice.html#modules-16", [
        [ "Piper client", "md_todo_2mvp__voice.html#piper-client", null ],
        [ "Cache", "md_todo_2mvp__voice.html#cache", null ],
        [ "Delivery", "md_todo_2mvp__voice.html#delivery", null ]
      ] ],
      [ "Observability", "md_todo_2mvp__voice.html#observability-18", null ],
      [ "Technical Decisions", "md_todo_2mvp__voice.html#technical-decisions-16", null ],
      [ "Target Modules &amp; Interfaces", "md_todo_2mvp__voice.html#target-modules--interfaces-16", null ],
      [ "Success Criteria", "md_todo_2mvp__voice.html#success-criteria-16", null ]
    ] ],
    [ "MVP Web", "md_todo_2mvp__web.html", [
      [ "Goal", "md_todo_2mvp__web.html#goal-17", null ],
      [ "Scope", "md_todo_2mvp__web.html#scope-17", null ],
      [ "Modules", "md_todo_2mvp__web.html#modules-17", [
        [ "Ingestion", "md_todo_2mvp__web.html#ingestion", null ],
        [ "Prompt", "md_todo_2mvp__web.html#prompt-7", null ]
      ] ],
      [ "Observability", "md_todo_2mvp__web.html#observability-19", null ],
      [ "Technical Decisions", "md_todo_2mvp__web.html#technical-decisions-17", null ],
      [ "Target Modules &amp; Interfaces", "md_todo_2mvp__web.html#target-modules--interfaces-17", null ],
      [ "Success Criteria", "md_todo_2mvp__web.html#success-criteria-17", null ]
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
        [ "[1.3.0] - 2026-12-07", "md_CHANGELOG.html#autotoc_md130---2026-12-07", [
          [ "Added", "md_CHANGELOG.html#added", null ],
          [ "Changed", "md_CHANGELOG.html#changed", null ],
          [ "Fixed", "md_CHANGELOG.html#fixed", null ]
        ] ],
        [ "[1.2.0] - 2026-12-06", "md_CHANGELOG.html#autotoc_md120---2026-12-06", [
          [ "Added", "md_CHANGELOG.html#added-1", null ],
          [ "Changed", "md_CHANGELOG.html#changed-1", null ],
          [ "Fixed", "md_CHANGELOG.html#fixed-1", null ]
        ] ],
        [ "[1.1.0] - 2026-12-06", "md_CHANGELOG.html#autotoc_md110---2026-12-06", [
          [ "Added", "md_CHANGELOG.html#added-2", null ],
          [ "Changed", "md_CHANGELOG.html#changed-2", null ],
          [ "Fixed", "md_CHANGELOG.html#fixed-2", null ]
        ] ],
        [ "[1.0.0] - 2026-12-05", "md_CHANGELOG.html#autotoc_md100---2026-12-05", [
          [ "Breaking", "md_CHANGELOG.html#breaking", null ],
          [ "Added", "md_CHANGELOG.html#added-3", null ],
          [ "Changed", "md_CHANGELOG.html#changed-3", null ],
          [ "Fixed", "md_CHANGELOG.html#fixed-3", null ]
        ] ],
        [ "[0.0.9] - 2026-12-03", "md_CHANGELOG.html#autotoc_md009---2026-12-03", [
          [ "Changed", "md_CHANGELOG.html#changed-4", null ]
        ] ],
        [ "[0.0.8] - 2026-12-02", "md_CHANGELOG.html#autotoc_md008---2026-12-02", [
          [ "Changed", "md_CHANGELOG.html#changed-5", null ]
        ] ]
      ] ]
    ] ],
    [ "Character Specification: Samantha Lambarquni", "md_tools_2ComfyUI_2character__spec.html", [
      [ "1. Meta Data", "md_tools_2ComfyUI_2character__spec.html#autotoc_md1-meta-data", null ],
      [ "2. Physical Build", "md_tools_2ComfyUI_2character__spec.html#autotoc_md2-physical-build", null ],
      [ "3. Facial Architecture", "md_tools_2ComfyUI_2character__spec.html#autotoc_md3-facial-architecture", null ],
      [ "4. Hair Specifications", "md_tools_2ComfyUI_2character__spec.html#autotoc_md4-hair-specifications", null ],
      [ "5. Skin and Modification Details", "md_tools_2ComfyUI_2character__spec.html#autotoc_md5-skin-and-modification-details", null ],
      [ "6. Piercings and Permanent Accessories", "md_tools_2ComfyUI_2character__spec.html#autotoc_md6-piercings-and-permanent-accessories", null ],
      [ "7. Style and Wardrobe", "md_tools_2ComfyUI_2character__spec.html#autotoc_md7-style-and-wardrobe", null ],
      [ "8. Mirroring and Perspective Rules", "md_tools_2ComfyUI_2character__spec.html#autotoc_md8-mirroring-and-perspective-rules", null ]
    ] ],
    [ "Namespaces", "namespaces.html", [
      [ "Namespace List", "namespaces.html", "namespaces_dup" ],
      [ "Namespace Members", "namespacemembers.html", [
        [ "All", "namespacemembers.html", "namespacemembers_dup" ],
        [ "Functions", "namespacemembers_func.html", null ],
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
        [ "Enumerations", "functions_enum.html", null ],
        [ "Related Symbols", "functions_rela.html", null ]
      ] ]
    ] ],
    [ "Files", "files.html", [
      [ "File List", "files.html", "files_dup" ],
      [ "File Members", "globals.html", [
        [ "All", "globals.html", null ],
        [ "Functions", "globals_func.html", null ],
        [ "Typedefs", "globals_type.html", null ],
        [ "Enumerations", "globals_enum.html", null ]
      ] ]
    ] ]
  ] ]
];

var NAVTREEINDEX =
[
"LICENSE.html",
"classaw_1_1smlq__sfw_1_1channel__tg_1_1RequestTracker.html",
"classaw_1_1smlq__sfw_1_1core_1_1channel_1_1IChannel.html#a136e0e538c136991593c32acbfab1e2e",
"conceptaw_1_1smlq__sfw_1_1core_1_1TraceIdSource.html",
"index.html#module-dependencies",
"md_todo_2mvp__messages.html#message-operations",
"namespaceaw_1_1smlq__sfw_1_1channel__tg.html#a5750630ed92d79a3a4f94bd9b3bc2d4aa58fe2bf826dfd110e0b140b903878e43",
"namespaceaw_1_1smlq__sfw_1_1telemetry.html#ab6fee16c7ed26a212a9bbe3fabc19e4e",
"structTelegramConfig.html#a15475ea5a240653a8fb3a803ea44a0c5",
"structaw_1_1smlq__sfw_1_1core_1_1MemoryMessage.html#a541d90308136c353698a19c7ba02a8b7",
"structaw_1_1smlq__sfw_1_1qr_1_1QrCode.html#acc0c5321289bb782466026ddc74cd8f7",
"structchannel__tg__test_1_1TelegramConfig.html#af417893ebad2446300cb79f45ef8b8cb"
];

const SYNCONMSG = 'click to disable panel synchronization';
const SYNCOFFMSG = 'click to enable panel synchronization';
const LISTOFALLMEMBERS = 'List of all members';