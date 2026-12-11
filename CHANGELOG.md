<!-- AUTO-GENERATED — DO NOT EDIT MANUALLY. Updated by the GitHub Actions release pipeline. -->

# Changelog

All notable changes to this project will be documented in this file.

The format is based on [Keep a Changelog](https://keepachangelog.com),
and this project adheres to [Semantic Versioning](https://semver.org).

## [1.6.0] - 2026-12-11

### Added

- [7c8c6b1](https://github.com/ai-warevo/smlq_sfw/commit/7c8c6b1974694bc35f11e2a9e36db5f41b460cfd) add the process harness and the scripted channel
- [644fd82](https://github.com/ai-warevo/smlq_sfw/commit/644fd829f582f51439a83e2d6831dd652be771c2) add the deterministic turn graph
- [523652e](https://github.com/ai-warevo/smlq_sfw/commit/523652e8667285b547626bb1143c300f44c53e2b) add the in-process channel harness
- [d56b313](https://github.com/ai-warevo/smlq_sfw/commit/d56b3132bf41476645406bfa83110f0c45c032dc) add the scenario runner and coverage check
- [1754617](https://github.com/ai-warevo/smlq_sfw/commit/17546179a5d75a9b79d9b2aa13d44bf042942512) the human and agent indexes are checked separately
- [6e1c5e2](https://github.com/ai-warevo/smlq_sfw/commit/6e1c5e24c95f389ed1d5a6694ac90e0d77d79218) the mood, the profile and the config watch reach the dashboard
- [dca5cd2](https://github.com/ai-warevo/smlq_sfw/commit/dca5cd227a280be1effd6378bb55757d9babf8f4) a transcript is answered as if typed
- [2960cd3](https://github.com/ai-warevo/smlq_sfw/commit/2960cd38456ec4a8785f19e5cc1e1dc0ba61849b) a transcript or description is stored and searchable
- [659b5f0](https://github.com/ai-warevo/smlq_sfw/commit/659b5f0e6e27533f2517cf0a7544ef3fcaaceb92) a transcriber over the shared transport
- [da2b58c](https://github.com/ai-warevo/smlq_sfw/commit/da2b58c4a38fd101f048912ebb841b1e0606c176) a voice note is accepted only under the caps
- [dc01c4e](https://github.com/ai-warevo/smlq_sfw/commit/dc01c4e0d43f37251608aea0e6b657d9ce8561a9) the five v1 tools
- [465b92f](https://github.com/ai-warevo/smlq_sfw/commit/465b92f8ce3eccaef9d207e9a6555631dee5da71) channel queries are chat-scoped and read-only
- [d02a467](https://github.com/ai-warevo/smlq_sfw/commit/d02a4673190432f6b54409cc973a887960cfa610) the model may call a native tool, inside one bounded loop
- [f8282af](https://github.com/ai-warevo/smlq_sfw/commit/f8282afde944ad5c363171404ca9a117b4651e6a) tool execution is a sibling domain
- [f37dfc2](https://github.com/ai-warevo/smlq_sfw/commit/f37dfc20c767cf3cb7e01a21cbafa9305eb78e41) a reply asked for in her sleep is deferred
- [baa736a](https://github.com/ai-warevo/smlq_sfw/commit/baa736ae6bcf0c7cc7d3ee5b1e9a4284529000cd) the character knows whether she is awake
- [1a401d2](https://github.com/ai-warevo/smlq_sfw/commit/1a401d235fb9dd071ddc13bb470026643d4a3d20) every turn starts from one trigger
- [5c94902](https://github.com/ai-warevo/smlq_sfw/commit/5c94902584f748d7a08298bda644dd40012b49a3) a proactive intent becomes one message
- [285fea0](https://github.com/ai-warevo/smlq_sfw/commit/285fea0b75be716810690b0ab4fe9a489e796f44) a policy decides when she writes first

### Changed

- [a7f5159](https://github.com/ai-warevo/smlq_sfw/commit/a7f5159bd8cac7573c795a9b6f84223b38100747) one turn pipeline serves the reply path

### Fixed

- [7d190fc](https://github.com/ai-warevo/smlq_sfw/commit/7d190fc75885f7f0bcc7e73454db002f7f265779) build and run the harness with msvc
- [23209e7](https://github.com/ai-warevo/smlq_sfw/commit/23209e74247208822f309ce787acac31eb1e844f) suppress SQLite's wal-index header false positive
- [4637279](https://github.com/ai-warevo/smlq_sfw/commit/4637279af4c6df03cad7b11ac7e5df82330a5ae9) lint the e2e harness in the lint tree
- [6ca0137](https://github.com/ai-warevo/smlq_sfw/commit/6ca0137cc5ec678877f73ba9aa1dd0b9881c130a) build the sandbox config from tracked files
- [7a29d8a](https://github.com/ai-warevo/smlq_sfw/commit/7a29d8a73d630866e524feb8c54faa307bf67452) the Win32 watch polls the config file, so a reload works there
- [5680f44](https://github.com/ai-warevo/smlq_sfw/commit/5680f444a995b66d4d7d7a9ee2226571add8433e) the tests compile without a warning under /WX
- [9472edb](https://github.com/ai-warevo/smlq_sfw/commit/9472edbb0f1fd9042e04b595f23beaeb8e5b28c1) the completion fuzz target follows the http response

## [1.5.0] - 2026-12-10

### Added

- [edbf587](https://github.com/ai-warevo/smlq_sfw/commit/edbf5878c3c8d33e086c0864984b5c14d0342fec) fuzz the untrusted parsers
- [52afcb2](https://github.com/ai-warevo/smlq_sfw/commit/52afcb295a51226549ba7e8d258cd0df3d2b4f0e) trace every turn step and run AI evals
- [6a47426](https://github.com/ai-warevo/smlq_sfw/commit/6a47426822558fe37b1ce118907c70cb5535c559) mood colours the reply prompt
- [c33420d](https://github.com/ai-warevo/smlq_sfw/commit/c33420d3dfbaaa0ff6cef573903f7bca2d7a060a) style examples are chosen by mood
- [b907302](https://github.com/ai-warevo/smlq_sfw/commit/b907302cd0ce217c3fb5533564649747a71f0bdd) the model may propose a bounded mood delta
- [ae521e8](https://github.com/ai-warevo/smlq_sfw/commit/ae521e8d22cb8b8e214c147ac02f8e959077d754) a bounded mood is persisted per chat
- [603db6d](https://github.com/ai-warevo/smlq_sfw/commit/603db6de91f7143aa1b142ad8d574b999fbc3f88) the log level reloads, the rest needs a restart
- [37a9106](https://github.com/ai-warevo/smlq_sfw/commit/37a91068713d2ac40492252578fb81d0a230cd20) the system prompt reloads without a restart
- [e1092b9](https://github.com/ai-warevo/smlq_sfw/commit/e1092b9a28a244b83c22cd585eab7f0d9d47e784) the configuration file is watched
- [22a06af](https://github.com/ai-warevo/smlq_sfw/commit/22a06afce1db7a110e79ace97b3ba61a336b1301) replies carry the character's typos
- [00ef9f9](https://github.com/ai-warevo/smlq_sfw/commit/00ef9f934545e4188bff69f11601700b5ad412b8) the approved style reaches the prompt
- [387d3e8](https://github.com/ai-warevo/smlq_sfw/commit/387d3e8c4f0b91f9245acd79c111326866deb47f) an approved profile is read, never edited
- [2e08df7](https://github.com/ai-warevo/smlq_sfw/commit/2e08df77e4797df549a337ed429377ee8522f643) --import-history imports before the bot starts
- [8b9d306](https://github.com/ai-warevo/smlq_sfw/commit/8b9d3066a3521c08f9746f4d0029555bfb8d6f80) a Telegram JSON export imports into memory
- [4197309](https://github.com/ai-warevo/smlq_sfw/commit/41973091c36cefe5a10ac1bcdc0ca7ffd0ce5234) the prompt uses the facts it knows
- [f65b5ca](https://github.com/ai-warevo/smlq_sfw/commit/f65b5cabe3d9a86bb99e60b9047b7bf7b4114c75) a reply is followed by a bounded fact extraction
- [9c307ec](https://github.com/ai-warevo/smlq_sfw/commit/9c307ec04ecabc193c19d1f32ca380e55ee443f5) a fact is one row per chat and key
- [e706d6a](https://github.com/ai-warevo/smlq_sfw/commit/e706d6ab9619f44522c14dc7764407a0c7309e9a) a tracked base file with one override per run mode
- [0d314d8](https://github.com/ai-warevo/smlq_sfw/commit/0d314d8b8b7f03e97f4368df48e715292c23975f) local-docker-all runs the bot inside the development container
- [c1ac3f7](https://github.com/ai-warevo/smlq_sfw/commit/c1ac3f718128fd06c104bce10a24c772412c1264) embedding and recall panels on the dashboard
- [f7bca82](https://github.com/ai-warevo/smlq_sfw/commit/f7bca829161ea314e98c8925c353aaed4bd82026) older similar conversations in the reply prompt

### Changed

- [4d4a8df](https://github.com/ai-warevo/smlq_sfw/commit/4d4a8df2ba5459a22c8edc0e43d8d6ada76ec850) the datasets live under tools/evals
- [cd41b34](https://github.com/ai-warevo/smlq_sfw/commit/cd41b3421c954b5a7e28ed8394a687259c2b3616) keep the config files under app/
- [6b72ac9](https://github.com/ai-warevo/smlq_sfw/commit/6b72ac9dd291d20a63efbdf4d0ca9852810a0516) one run target per place the bot runs
- [f2b379c](https://github.com/ai-warevo/smlq_sfw/commit/f2b379ce2fa0ddc5d85ed5e589a1e4d307faa6de) one file per migration with an up and a down

### Fixed

- [39569f0](https://github.com/ai-warevo/smlq_sfw/commit/39569f0c5dbd3394af8abaea8ebfd5e3962190c7) pass the docs, gcc-asan and MSVC jobs
- [323fd1b](https://github.com/ai-warevo/smlq_sfw/commit/323fd1b2c6648b44538fd9c3a1f0ed3b354d24df) ignore the container-endpoint config the run docs prescribe

## [1.4.0] - 2026-12-09

### Added

- [f2d3059](https://github.com/ai-warevo/smlq_sfw/commit/f2d30596a2f4c2b2a44ca3f9f9053338bbeab27b) a durable conversation and one bounded reply per burst
- [fff1e35](https://github.com/ai-warevo/smlq_sfw/commit/fff1e3504f07f49ecd1784af01b1761170898f3a) a wipe primitive and a move-only secret string
- [24346a7](https://github.com/ai-warevo/smlq_sfw/commit/24346a7d52734c01770ef6ded04e4e3a5e462fdb) one attention lane — coalesced batches, the husband first, and the two lane metrics
- [6e14f37](https://github.com/ai-warevo/smlq_sfw/commit/6e14f3722b4a58effebef583b2cc0fa7ce181361) the ponytail markers are a generated ledger the gate keeps current
- [dc64c2f](https://github.com/ai-warevo/smlq_sfw/commit/dc64c2f7a8b9b2e0af0f1658034ee742b8d86d54) docs-check — the gate and CI fail on an unindexed page, an undocumented target or a broken link
- [ca203f8](https://github.com/ai-warevo/smlq_sfw/commit/ca203f8733cf50d8234fbcc622205ec5db0eea5d) make local-stack — the host-run bot with its Docker sidecars in one target
- [6690b69](https://github.com/ai-warevo/smlq_sfw/commit/6690b6937658a1b09a4c5adfdf703d58a60f6c6a) the dashboards see a bot run on the host — a second scrape job and a target for it

### Changed

- [1f5c3a3](https://github.com/ai-warevo/smlq_sfw/commit/1f5c3a3ec6824ea5d52feebc1d519f6a06b1c85d) the lifecycle translation unit splits by responsibility
- [9429c8a](https://github.com/ai-warevo/smlq_sfw/commit/9429c8ac43be741d10654eee6bc174aef9b28139) the graph, the log setup and the signal source leave runtime.cpp
- [9b60a55](https://github.com/ai-warevo/smlq_sfw/commit/9b60a55c867890953e6126fcb7fc85ec167e79b5) the test support is one header per fake and per fixture area
- [bda842d](https://github.com/ai-warevo/smlq_sfw/commit/bda842d89520350b6fe07097928dc79971d4ddb6) src/ is a ladder of two ordered directories
- [68b148d](https://github.com/ai-warevo/smlq_sfw/commit/68b148d54b6e56191fc97130067c1177d1cc53ad) the config is parsed and validated a section at a time
- [58136a1](https://github.com/ai-warevo/smlq_sfw/commit/58136a1e954a4cd4263c55bc1cc625c94ae4dbbc) the config's secret copies are wiped by their owners
- [dd8a9e7](https://github.com/ai-warevo/smlq_sfw/commit/dd8a9e790b8bdc662c04f34656d92742881d6dbf) the login credential is one secret string from the console to TDLib
- [82981e3](https://github.com/ai-warevo/smlq_sfw/commit/82981e37ad98a7bb540ba2942d3eabc81683d506) src/ is a ladder of seven subdirectories
- [ff55723](https://github.com/ai-warevo/smlq_sfw/commit/ff557234e99e1edd974eff96b0271025a763c9b9) four files at the 500-line ceiling split along their responsibility
- [1210aa5](https://github.com/ai-warevo/smlq_sfw/commit/1210aa572b771eeb357a77d7348b72d806214e53) fold compose.mk into local.mk and a new prod.mk
- [c939a6c](https://github.com/ai-warevo/smlq_sfw/commit/c939a6c287cb4dabc6e0eda7b1339cd7d3c6c121) split the Makefile into mk/ modules, launch examples above every target
- [cd79991](https://github.com/ai-warevo/smlq_sfw/commit/cd799918081d86939d9dd870532a1b50bf581f1a) split Makefile targets by scope and modularize Compose overlays

### Fixed

- [fedb9b4](https://github.com/ai-warevo/smlq_sfw/commit/fedb9b4b2b81030072f0bd1f0247cc19aa51e9bb) brain
- [d9c66da](https://github.com/ai-warevo/smlq_sfw/commit/d9c66da306c33d2205d166dfcecbb103b49beb3c) the owner-only ACE is stored as one entry, not two
- [ec3e6a1](https://github.com/ai-warevo/smlq_sfw/commit/ec3e6a11f5d6be6b315bd1b4cb2527310539fc52) the signal handover is release/acquire, so the run frame can be reused
- [513d390](https://github.com/ai-warevo/smlq_sfw/commit/513d390174d1381de3c7c37134716f12477d8ecc) NOMINMAX stops windows.h from defining max
- [d2be6d1](https://github.com/ai-warevo/smlq_sfw/commit/d2be6d1a22bdc7608a7bd659b62cf421324ac8d6) the write token reaches only the job that uses it
- [0ec4bc0](https://github.com/ai-warevo/smlq_sfw/commit/0ec4bc00ae7af5b62a40ee6f51bc146c2789adda) the gate never evaluates a file name
- [f17c9cd](https://github.com/ai-warevo/smlq_sfw/commit/f17c9cdd2cd509ce35fdd8f95c8a7ba61f542ee6) every OS half fails closed and bounds what it reads
- [2f50c97](https://github.com/ai-warevo/smlq_sfw/commit/2f50c9727a9901e2e6e4bff01e047f397f6ba45f) configuration is decoded checked, an endpoint is a type
- [bc939db](https://github.com/ai-warevo/smlq_sfw/commit/bc939db78a2832a08adf4dc9db288f7c079b1daa) the model transport and the metrics server survive a hostile peer
- [717766f](https://github.com/ai-warevo/smlq_sfw/commit/717766f955aaa8a80e90b0ef6e3c70dc75170369) stopping, restarting and cancelling leave no state behind
- [755b027](https://github.com/ai-warevo/smlq_sfw/commit/755b02755df1f79cd83bc8affe1b7bbc875ea3cd) shutdown owns every delivery and the run owns its stop
- [95b5249](https://github.com/ai-warevo/smlq_sfw/commit/95b52494975874b6cb6ab55e6a02836edd9d7725) the client and the stop are one synchronized state
- [bd7076f](https://github.com/ai-warevo/smlq_sfw/commit/bd7076fb0de16d24ae977d6875d313ee41fc05ab) no throw escapes the receive or prompt thread, no stop hangs
- [04ad4f0](https://github.com/ai-warevo/smlq_sfw/commit/04ad4f0133cb511fdfd5a4bfd86aa6bbe292fb3a) grant the coverage call the write its report job declares, so on_pr__main starts
- [30f630a](https://github.com/ai-warevo/smlq_sfw/commit/30f630abb93ddea4b7702277b28397805e677379) Doxyfile carries SECURITY.md, so the README and CONTRIBUTING links resolve
- [7291c75](https://github.com/ai-warevo/smlq_sfw/commit/7291c753afc11e2a731e559fe08ffce7f424c33d) fix race
- [c4d3325](https://github.com/ai-warevo/smlq_sfw/commit/c4d3325a7fb49fb737b44048fe59bb7a528ba54a) review of cd799918 — format stays common, down reaches the double, the tests keep their teeth

## [1.3.0] - 2026-12-07

### Added

- [98b7c35](https://github.com/ai-warevo/smlq_sfw/commit/98b7c350d3ac874043b407f2e72b9bdcec0e1f33) an observability profile — Prometheus and Grafana over the bot's /metrics
- [feda933](https://github.com/ai-warevo/smlq_sfw/commit/feda933d5b8a68cb333a66b474e1b68f2fee680e) name the unhandled update, never print its body
- [0ef1995](https://github.com/ai-warevo/smlq_sfw/commit/0ef19958a2bd48818505f3535d46fdf57cd82887) the LLM path reports llm_requests_total and llm_generation_latency_seconds
- [7f68854](https://github.com/ai-warevo/smlq_sfw/commit/7f68854396b450e476f7715cdcbdb3a2e66a100f) llm.use_mock switches the reply pipeline to the WireMock double
- [3af572a](https://github.com/ai-warevo/smlq_sfw/commit/3af572a70c69a495e00b4b2154782205d3b18e35) make the llama servers reachable from outside Compose
- [33c0573](https://github.com/ai-warevo/smlq_sfw/commit/33c0573bef590c4ab212f216ca128b3c72f955c0) move the system prompt to llm.system_prompt
- [ee489ec](https://github.com/ai-warevo/smlq_sfw/commit/ee489eca1be776c51ff8f61b4d390b22cb1d26ca) reply through llama.cpp — Alpha 2 client, handler and wiring

### Changed

- [7c0e880](https://github.com/ai-warevo/smlq_sfw/commit/7c0e88078ff01bb7f1fa5b691dc57acb344cc554) one docker-* style for every Compose target and variable
- [8d5431e](https://github.com/ai-warevo/smlq_sfw/commit/8d5431ef40ca462d289cc7cb046bb089c9b18fec) split TgChannel across three translation units; close task 073
- [14a257e](https://github.com/ai-warevo/smlq_sfw/commit/14a257e831bf5d2e9c5da9e546d4ad5185b2257c) move the prompt thread into a PromptThread unit; close task 072
- [b20586e](https://github.com/ai-warevo/smlq_sfw/commit/b20586e40f8757df04857ae57fb14123a8005baa) decide inbound acceptance in an InboundPolicy; close task 071
- [5c82748](https://github.com/ai-warevo/smlq_sfw/commit/5c82748d01c6fe03594eb5daa186acc4ddcdf1fb) move the roster and the dedup cache into Roster and SeenMessages; close task 070
- [7610ee6](https://github.com/ai-warevo/smlq_sfw/commit/7610ee62ea8816a3a583df26d9d75cfb9c3b1541) move the limiters into OutboundLimiter and SenderLimiter; close task 069
- [978fbbc](https://github.com/ai-warevo/smlq_sfw/commit/978fbbc4da972077028d2e4eaf29a55fd708c945) move request bookkeeping into RequestTracker and InflightSends; close task 068
- [1afa1e9](https://github.com/ai-warevo/smlq_sfw/commit/1afa1e98c46ed83e459dfb083020348f80da6050) move the pure outbound helpers out of tg_channel.cpp; close task 067

### Fixed

- [7dd1bfc](https://github.com/ai-warevo/smlq_sfw/commit/7dd1bfc921e49d9902856fc3d983fd1f3d32db1f) the build identity is written when CMake configures, so --version is never one build stale
- [96495c0](https://github.com/ai-warevo/smlq_sfw/commit/96495c082be5dfaee91bf016cbbc51c55654eb2e) LlmHandler takes its clock as an injection, as EchoHandler does
- [86a898f](https://github.com/ai-warevo/smlq_sfw/commit/86a898f07e52b88a2a2b8aa95337968cdd6a9c6b) the reply validator counts characters, as the schema does, and never throws on a null
- [bd82f13](https://github.com/ai-warevo/smlq_sfw/commit/bd82f13a1a9257b4eb5daf68d6c16deb6419076f) make docker-check run at all, and compare like with like
- [49619c3](https://github.com/ai-warevo/smlq_sfw/commit/49619c3bf96bf51f7d3eaa58abf19cbeab83e9c1) restore the newline a comment swallowed, and make the gate see the class
- [8343c38](https://github.com/ai-warevo/smlq_sfw/commit/8343c3828700e838c7cccca3c400f88ce6ca4e5e) deterministic per-chat order test and ASCII test names

## [1.2.0] - 2026-12-06

### Added

- [79feb79](https://github.com/ai-warevo/smlq_sfw/commit/79feb7906501d02004513d533fb31e3f38675dac) compile the version and git revision into the binary

### Changed

- [4c3d060](https://github.com/ai-warevo/smlq_sfw/commit/4c3d060d0f378e43b103c0024900250b35cf7c4c) drop the unused ZLIB find_package, the ignored argc and the stale git rules
- [fad53cb](https://github.com/ai-warevo/smlq_sfw/commit/fad53cbf496d963d2207f3e4599d94e6edb55aa2) the logger formats with fmt, and a log call never throws
- [dd3cb7e](https://github.com/ai-warevo/smlq_sfw/commit/dd3cb7e918a65b3131430eb6f638738dceffef99) remove the placeholder modules and their commented-out contracts

### Fixed

- [dd488a7](https://github.com/ai-warevo/smlq_sfw/commit/dd488a74a99a7a00e2bbfb9b5f39f8599206ef35) cut the startup backlog boundary from Telegram's clock, not the host's

## [1.1.0] - 2026-12-06

### Added

- [29f78d6](https://github.com/ai-warevo/smlq_sfw/commit/29f78d6d4eea3550dac3a7010ce52fc545a3828f) compiler warnings on every target, errors in CI
- [8c86ccb](https://github.com/ai-warevo/smlq_sfw/commit/8c86ccbf6f7f2819432cae36c762728957fed7a5) rotating, appended log file from config, flushed and thread-tagged
- [aeb6de8](https://github.com/ai-warevo/smlq_sfw/commit/aeb6de8bad6e6f8a4fa7da5a4ce26fc16f204c78) log in by phone code when telegram.phone is set
- [92f88c1](https://github.com/ai-warevo/smlq_sfw/commit/92f88c15e7794417e9e6a214e102e152d1618c4b) order a handler's work per chat and bound it process-wide
- [474856b](https://github.com/ai-warevo/smlq_sfw/commit/474856b76079a009a174a666ae60f5a0c2ed9876) keep the TDLib session owner-only and optionally encrypted
- [0552cc9](https://github.com/ai-warevo/smlq_sfw/commit/0552cc9a6df273a69737ee99d74194a571867bf2) render the QR login in-process, so it works on Windows

### Changed

- [d057fa6](https://github.com/ai-warevo/smlq_sfw/commit/d057fa67612320372ded68569656ead5fa5665e7) one trace-id source in core; AGENTS.md stops calling the id aliases strong
- [3595ca5](https://github.com/ai-warevo/smlq_sfw/commit/3595ca5e3920c0dbfcec45024823b51598189546) carry the multi-step recipes in scripts/*.py, keep Make thin
- [c905e14](https://github.com/ai-warevo/smlq_sfw/commit/c905e149fc5e5a7eac0a7e561e7dbbff7229dc54) keep only the settings Alpha 1 reads and reject unknown keys by name
- [6f72606](https://github.com/ai-warevo/smlq_sfw/commit/6f726062d7285a02d454adb9273d1d8314e9bf53) a feature is a Handler<T>; the orchestrator owns only the lifetime
- [d059658](https://github.com/ai-warevo/smlq_sfw/commit/d059658aa96e1995e4a4cdacdbf9883e44581012) split the bus vocabulary by kind and enforce trace_id first
- [daac921](https://github.com/ai-warevo/smlq_sfw/commit/daac921263af15267aa1277d8bc5a9c93a698bdf) make the message discriminators enums before media lands
- [a34324f](https://github.com/ai-warevo/smlq_sfw/commit/a34324f2a28472ad2ae7374a8146ad34a0d2592b) split the CLI bootstrap from the host-agnostic runtime
- [6ece8f6](https://github.com/ai-warevo/smlq_sfw/commit/6ece8f685eae6f6e0309c0753a2e9626d3c7da31) add create_orchestrator so the composition root stops wiring the domain
- [21bc39d](https://github.com/ai-warevo/smlq_sfw/commit/21bc39d08416a9f6e2957a8aa5f64e3683481162) group lib/ into core, shared, infra and domains layers
- [b56d09a](https://github.com/ai-warevo/smlq_sfw/commit/b56d09a1c4ec617d4ea0f3323bcedc2ac5fa9d0a) move the QR encoder into its own leaf domain

### Fixed

- [79de87d](https://github.com/ai-warevo/smlq_sfw/commit/79de87dd413bdd78a94ccb82d3e359d2fcba2d2c) chat and sender types come from TDLib, not the id's sign
- [9c3259f](https://github.com/ai-warevo/smlq_sfw/commit/9c3259f337c0161b45634ecef3f393a5f069aebe) default PRESET follows the host; stop Conan writing a root CMakeUserPresets.json
- [fb916d2](https://github.com/ai-warevo/smlq_sfw/commit/fb916d2031ef8feb711c689e08425868b5ef667c) set received_at from TDLib's date, drop IncomingMessage fields no producer sets
- [d72f4bb](https://github.com/ai-warevo/smlq_sfw/commit/d72f4bbd2660d3d29250de3825b5fc4047600659) give the dev image the tools the documented workflow needs
- [a0c7432](https://github.com/ai-warevo/smlq_sfw/commit/a0c743285b696a3891161fafbdfd8bc706dc399f) decouple the bot from the LLM server, split CPU/GPU, pin every image
- [06dd576](https://github.com/ai-warevo/smlq_sfw/commit/06dd576ef55b4be3322defa1031aa3b1f1ebb8c9) give every outbound refusal a stable code and its trace
- [dffa402](https://github.com/ai-warevo/smlq_sfw/commit/dffa402f43d9d0ef3506a595f9b817acd1e42822) validate outgoing text at the send boundary and split long replies
- [41f31b2](https://github.com/ai-warevo/smlq_sfw/commit/41f31b2a6923580eb5cb338382b98b21b9f3f8d2) follow updateUser for the contact allowlist and rebuild it on re-authorisation
- [bc61207](https://github.com/ai-warevo/smlq_sfw/commit/bc61207ed58eef4716f7954f4d9851604c2081e7) evict the dedup cache by insertion order with a ten-minute TTL
- [07d4ade](https://github.com/ai-warevo/smlq_sfw/commit/07d4ade5acfefb6f4db5b41c5731543a508b3e3b) make the receive loop its own exception boundary
- [2a40aed](https://github.com/ai-warevo/smlq_sfw/commit/2a40aeddce3b19e8911de70f861798f1f248bb5f) shut down in order: stop accepting, drain at the root, close TDLib explicitly
- [45a80e3](https://github.com/ai-warevo/smlq_sfw/commit/45a80e331fd278a50a724d0bda14139cd1344d1b) check trace_id first only where offsetof is defined, so MSVC Debug compiles
- [47abed9](https://github.com/ai-warevo/smlq_sfw/commit/47abed91197429a9fe7c1fb5edfd313707db44a9) parse log_level once, case-insensitively, with no silent fallback
- [9417a07](https://github.com/ai-warevo/smlq_sfw/commit/9417a071f9332e3d97caefc141cbd7378ce4d468) stop writing the QR login link to the log
- [0a176f3](https://github.com/ai-warevo/smlq_sfw/commit/0a176f3ae76234fd3ef9c3b6fb87edc2346bec60) make the prod image run under compose and keep the logger from killing start-up
- [ed8e002](https://github.com/ai-warevo/smlq_sfw/commit/ed8e00206120ac2c8dc4fde54749f352159d688c) inject the trace-id source and cover concurrent echo and trace-id generation

## [1.0.0] - 2026-12-05

### Breaking

- replace `.env` with `config.json`

### Added

- limit sendMessage per chat and log limiter drops
- connect through a Telegram proxy from a share link
- tolerate connect blips with telegram.connect_attempts windows
- fail loudly when Telegram is unreachable; expose connected health
- implement run_command on Win32 so the QR login renders there
- `--version` / `-v` and `--help` / `-h`: print the version and configure-time build metadata (build type, compiler, OS/arch) or the usage, and exit `0` without touching `config.json` or the logger
- CI starts the installed binary in every preset: the CTest case `smlq_sfw_version_smoke`, `make smoke` after `make test`, and `smlq_sfw --version` in `Dockerfile.prod`
- make app run graph testable
- expose /metrics and /health endpoints with Prometheus metrics
- Health state and Prometheus metrics (`/health`, `/metrics` on `metrics_bind`); Compose and `Dockerfile.prod` health checks fail while the channel is not authorized
- enforce per-sender and global rate limits
- `telegram.proxy`: connect through an MTProto or SOCKS5 proxy given as a Telegram share link (`tg://proxy?…`, `tg://socks?…`, or the same under `https://t.me/`). The link is the single source of truth: with none, the channel disables the proxy TDLib remembered from an earlier start

### Changed

- move every OS-specific block into lib/platform
- inject the echo delay, sleeper, clocks and trace-id source
- make the channel a complete bus participant
- run the Fable 5.2 audit
- drop test hooks, keep TDLib private to the adapter
- wrap td::ClientManager behind the ITdClient seam

### Fixed

- wait for echo completion before stopping test orchestrator
- track requests by query id; trace send outcomes
- log TDLib connection state changes
- fail start when the tdlib directory cannot be created; CI builds Windows
- make the Win32 signal and terminal_echo halves compile
- make the signal flag a lock-free atomic so TSan sees the handoff
- ask again for a rejected code or password, fail dead ends
- make start()/stop() a single-shot lifecycle state machine
- move auth prompts off the TDLib receive thread
- Missing or invalid credentials are not rejected at startup
- start qrencode without a shell and validate the QR login link
- make signal handling async-signal-safe
- make logging after Logger::Shutdown a no-op
- return distinct exit codes and catch all startup exceptions
- prevent use-after-free by draining TaskGroup in Orchestrator::stop
- make sender allowlist fail closed

## [0.0.9] - 2026-12-03

### Changed

- Maintenance release

## [0.0.8] - 2026-12-02

### Changed

- Maintenance release