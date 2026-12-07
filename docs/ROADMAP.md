# smlq_sfw Roadmap

What is delivered, what is planned next, and the rule that keeps the two apart. The phase plans under `todo/` carry the product decisions and limits for what is not built yet, one document per phase; this page is their index.

## Delivered

**Alpha 1** — QR / phone / 2FA login, the receive loop, the husband + contacts filter, typing + the natural delay, the ordered shutdown and the `/health` + `/metrics` baseline.

**Alpha 2** — LLM replies through llama.cpp (`core::llm::ILLMClient` as a query, `lib/infra/llm`, `brain::LlmHandler`; the echo retired from production).

The flow is [ARCHITECTURE § Event Flow](ARCHITECTURE.md#event-flow), the reply's request and acceptance are its LLM reply contract, and the rules are cataloged by `RULE-*` ID in [DOMAIN_RULES.md](DOMAIN_RULES.md). A delivered phase's plan is removed once its lasting decisions have a home in `docs/`; what Alpha 2 deferred — the bounded recent-context prompt and `ILLMClient::embed` — is listed in Beta 1's plan.

## Planned phases

- **Beta 1 ([mvp_beta1.md](../todo/mvp_beta1.md))** — memory: `core::storage::IMemoryStore` and its `lib/infra/storage` implementation, declared by the phase.
- **Beta 2 ([mvp_beta2.md](../todo/mvp_beta2.md))** — initiative, mood and personality: `IMoodEngine`, `IProactiveEngine`, `IPersonalityEngine` behind `Handler`s, declared by the phase.
- **RC 1 ([mvp_rc1.md](../todo/mvp_rc1.md))** — voice, image, web: `ITTSClient`, `IImageGenerator` and `IWebContentSource` over `IHttpClient`, declared by the phase.
- **RC 2 ([mvp_rc2.md](../todo/mvp_rc2.md))** — user management and moderation behind `IChannelManagement`, declared by the phase.
- **Release ([mvp_release.md](../todo/mvp_release.md))** — the single-process production deployment of all of the above.

## Beyond the plans

Named as future, with no phase of their own:

- **Discord** — a later addition to the Telegram channel. It has no plan yet, and by the rule below nothing of it lands before one does.
- **PostgreSQL 16 + pgvector** — the migration seam `IMemoryStore` keeps open behind SQLite, taken when the scaling trigger is reached and recorded as an explicit ADR (§ Technical Decisions of [Beta 1](../todo/mvp_beta1.md) and [Release](../todo/mvp_release.md)).

## Nothing lands ahead of its phase

None of it is in the tree ahead of its phase. The contracts that used to be — an `ILLMClient`, an `IMemoryStore` and a `HttpClient` with every method commented out — had already drifted from these documents (`Task<GenerateResponse>` against `Task<std::expected<GenerateResponse, Error>>`, `HttpClient` against `IHttpClient`) with no compiler to notice, which is the fate of a declaration in a comment. The rule instead: a module is added by the phase that first calls it, interface, implementation or fake and one behavioural test in the same change, and its planned shape lives in the phase plans until then.
