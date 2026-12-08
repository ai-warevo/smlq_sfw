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
      [ "Content — what may be sent, and how a refusal is reported", "md_docs_2DOMAIN__RULES.html#content--what-may-be-sent-and-how-a-refusal-is-reported", null ],
      [ "Gaps", "md_docs_2DOMAIN__RULES.html#gaps", null ]
    ] ],
    [ "Running locally", "md_docs_2LOCAL.html", [
      [ "From source, on the host", "md_docs_2LOCAL.html#from-source-on-the-host", null ],
      [ "The development container", "md_docs_2LOCAL.html#the-development-container", null ],
      [ "One service alone, for running the bot on the host", "md_docs_2LOCAL.html#one-service-alone-for-running-the-bot-on-the-host", null ],
      [ "Test double for HTTP services", "md_docs_2LOCAL.html#test-double-for-http-services", null ]
    ] ],
    [ "smlq_sfw Roadmap", "md_docs_2ROADMAP.html", [
      [ "Delivered", "md_docs_2ROADMAP.html#delivered", null ],
      [ "Planned phases", "md_docs_2ROADMAP.html#planned-phases", null ],
      [ "Beyond the plans", "md_docs_2ROADMAP.html#beyond-the-plans", null ],
      [ "Nothing lands ahead of its phase", "md_docs_2ROADMAP.html#nothing-lands-ahead-of-its-phase", null ]
    ] ],
    [ "Runtime", "md_docs_2RUNTIME.html", [
      [ "Command line", "md_docs_2RUNTIME.html#command-line", null ],
      [ "Exit codes", "md_docs_2RUNTIME.html#exit-codes", null ],
      [ "Health endpoint", "md_docs_2RUNTIME.html#health-endpoint", null ]
    ] ],
    [ "MVP Beta 1 — Memory + Search", "md_todo_2mvp__beta1.html", [
      [ "Goal", "md_todo_2mvp__beta1.html#goal", null ],
      [ "Scope", "md_todo_2mvp__beta1.html#scope", null ],
      [ "Modules", "md_todo_2mvp__beta1.html#modules", [
        [ "Memory", "md_todo_2mvp__beta1.html#memory", null ],
        [ "Historical Ingestion", "md_todo_2mvp__beta1.html#historical-ingestion", null ],
        [ "Semantic Router", "md_todo_2mvp__beta1.html#semantic-router", null ],
        [ "Search", "md_todo_2mvp__beta1.html#search", null ],
        [ "Prompt Builder", "md_todo_2mvp__beta1.html#prompt-builder", null ]
      ] ],
      [ "Observability", "md_todo_2mvp__beta1.html#observability-1", null ],
      [ "Technical Decisions", "md_todo_2mvp__beta1.html#technical-decisions", null ],
      [ "Target Modules &amp; Interfaces", "md_todo_2mvp__beta1.html#target-modules--interfaces", null ],
      [ "Schema", "md_todo_2mvp__beta1.html#schema", null ],
      [ "Success Criteria", "md_todo_2mvp__beta1.html#success-criteria", null ]
    ] ],
    [ "MVP Beta 2 — Initiative, Emotions, Personality", "md_todo_2mvp__beta2.html", [
      [ "Goal", "md_todo_2mvp__beta2.html#goal-1", null ],
      [ "Scope", "md_todo_2mvp__beta2.html#scope-1", null ],
      [ "Modules", "md_todo_2mvp__beta2.html#modules-1", [
        [ "Mood Engine", "md_todo_2mvp__beta2.html#mood-engine", null ],
        [ "Proactive Engine", "md_todo_2mvp__beta2.html#proactive-engine", null ],
        [ "Personality Engine", "md_todo_2mvp__beta2.html#personality-engine", null ],
        [ "Prompt Builder and Brain", "md_todo_2mvp__beta2.html#prompt-builder-and-brain", null ]
      ] ],
      [ "Observability", "md_todo_2mvp__beta2.html#observability-2", null ],
      [ "Technical Decisions", "md_todo_2mvp__beta2.html#technical-decisions-1", null ],
      [ "Target Modules &amp; Interfaces", "md_todo_2mvp__beta2.html#target-modules--interfaces-1", null ],
      [ "Success Criteria", "md_todo_2mvp__beta2.html#success-criteria-1", null ]
    ] ],
    [ "MVP RC 1 — Photo, Voice, Web", "md_todo_2mvp__rc1.html", [
      [ "Goal", "md_todo_2mvp__rc1.html#goal-2", null ],
      [ "Scope", "md_todo_2mvp__rc1.html#scope-2", null ],
      [ "Modules", "md_todo_2mvp__rc1.html#modules-2", [
        [ "ComfyUI Client", "md_todo_2mvp__rc1.html#comfyui-client", null ],
        [ "TTS Client", "md_todo_2mvp__rc1.html#tts-client", null ],
        [ "Web Scraper", "md_todo_2mvp__rc1.html#web-scraper", null ],
        [ "External Services Integration", "md_todo_2mvp__rc1.html#external-services-integration", null ]
      ] ],
      [ "Observability", "md_todo_2mvp__rc1.html#observability-3", null ],
      [ "Technical Decisions", "md_todo_2mvp__rc1.html#technical-decisions-2", null ],
      [ "Target Modules &amp; Interfaces", "md_todo_2mvp__rc1.html#target-modules--interfaces-2", null ],
      [ "Success Criteria", "md_todo_2mvp__rc1.html#success-criteria-2", null ]
    ] ],
    [ "MVP RC 2 — User Management + Moderation", "md_todo_2mvp__rc2.html", [
      [ "Goal", "md_todo_2mvp__rc2.html#goal-3", null ],
      [ "Scope", "md_todo_2mvp__rc2.html#scope-3", null ],
      [ "Modules", "md_todo_2mvp__rc2.html#modules-3", [
        [ "User Manager", "md_todo_2mvp__rc2.html#user-manager", null ],
        [ "Group / Channel Manager", "md_todo_2mvp__rc2.html#group--channel-manager", null ],
        [ "Message Actions", "md_todo_2mvp__rc2.html#message-actions", null ],
        [ "Media Handler and Profile", "md_todo_2mvp__rc2.html#media-handler-and-profile", null ]
      ] ],
      [ "Observability", "md_todo_2mvp__rc2.html#observability-4", null ],
      [ "Technical Decisions", "md_todo_2mvp__rc2.html#technical-decisions-3", null ],
      [ "Target Modules &amp; Interfaces", "md_todo_2mvp__rc2.html#target-modules--interfaces-3", null ],
      [ "Success Criteria", "md_todo_2mvp__rc2.html#success-criteria-3", null ]
    ] ],
    [ "MVP Release — Full Feature Set", "md_todo_2mvp__release.html", [
      [ "Goal", "md_todo_2mvp__release.html#goal-4", null ],
      [ "Scope", "md_todo_2mvp__release.html#scope-4", null ],
      [ "Modules", "md_todo_2mvp__release.html#modules-4", [
        [ "All Previous Modules", "md_todo_2mvp__release.html#all-previous-modules", null ],
        [ "Telegram Advanced", "md_todo_2mvp__release.html#telegram-advanced", null ],
        [ "Infrastructure", "md_todo_2mvp__release.html#infrastructure", null ]
      ] ],
      [ "Observability", "md_todo_2mvp__release.html#observability-5", null ],
      [ "Technical Decisions", "md_todo_2mvp__release.html#technical-decisions-4", null ],
      [ "Target Modules &amp; Interfaces", "md_todo_2mvp__release.html#target-modules--interfaces-4", null ],
      [ "Success Criteria", "md_todo_2mvp__release.html#success-criteria-4", null ]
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
        [ "Enumerations", "functions_enum.html", null ]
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
"classaw_1_1smlq__sfw_1_1channel__tg_1_1TgChannel.html#a751cb5f6e47185016df4d919c1679f55",
"classaw_1_1smlq__sfw_1_1qr_1_1Grid.html#a9496fe9d1ab1a6a8d991e112fa67892b",
"functions_func_m.html",
"md_todo_2mvp__rc1.html#external-services-integration",
"namespaceaw_1_1smlq__sfw_1_1core.html#ad4320eb08ac9cc8627cca4b9efc9e5c7",
"response__validator_8hpp.html",
"structaw_1_1smlq__sfw_1_1core_1_1ProxyConfig.html#a325ab796283428c94ce174e3b765bd0d",
"structchannel__tg__test_1_1Fixture.html#a091bad83c956ccab432f7e44a7c4056f",
"test__lane__order_8cpp.html#ad041ab62b533076b692a6955158e6bc2"
];

const SYNCONMSG = 'click to disable panel synchronization';
const SYNCOFFMSG = 'click to enable panel synchronization';
const LISTOFALLMEMBERS = 'List of all members';