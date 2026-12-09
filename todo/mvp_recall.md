# MVP Recall

## Goal

The bot finds relevant older conversations for the current message and gives them to the reply prompt, so she recalls what was said before instead of only the recent window.

## Scope

- Embedding requests and a dedicated embedding model server.
- Semantic search over the stored conversation.
- Relevant excerpts in the prompt, with their provenance.

## Modules

### Embeddings

- `ILLMClient::embed` — `EmbeddingRequest` / `EmbeddingResponse` in `core/llm`, implemented in `lib/infra/llm` against `<llm.embedding_endpoint>/v1/embeddings`. That module stays the llama.cpp model server (chat, embeddings, vision, streaming) and grows no other service.
- A second `llama-server` service on a pinned embedding GGUF (768 dimensions), behind the CPU and GPU profiles; `make local-docker-models` copies the GGUF and prints its hash; [DOCKER § Profiles](../docs/DOCKER.md#profiles) carries the service and the model when this phase lands.
- Config: `llm.embedding_endpoint`, `llm.embedding_model`, `llm.embedding_dimension` (768). The configured dimension is pinned against the model's first response, never assumed — the model decides the dimension.
- Embeddings are generated asynchronously after a message commits: a failed embedding never rolls back the conversation record.

### Semantic router

- `IMemoryStore::similar_messages(chat_id, query_vector, limit)` — the store returns the hits over a bounded candidate set (the newest 32 messages), with cosine similarity computed in `lib/infra/storage` and the top 8 returned; global and `chat_id`-restricted. There is no separate router interface: one implementation and one consumer, so it stays behind the store rather than widening `core`.
- Float32 vectors stored as SQLite BLOBs with their model and dimension; a vector from another model or dimension is skipped, never compared.
- `embeddings` table (§ Schema), keyed by the message row.

### Prompt

- The prompt builder gains a semantic section from the hits, capped at 2,200 tokens inside the shared budget, whole messages truncated from the oldest end.
- Record the selected ids, the model, the scores and whether truncation occurred.

## Observability

- Add `embedding_requests_total{status}`, `memory_search_latency_seconds` and `memory_search_hits`.
- Add `EMBEDDING_DIMENSION_MISMATCH`; `MEMORY_SCHEMA_ERROR` covers the store.
- Never log message text.

## Technical Decisions

1. Application-side cosine search, no vector extension: the dataset is small and a native extension is a moving target. pgvector is the later migration seam.
2. The candidate window is the newest 32 messages ranked to 8 — bounded work on every message, no full scan.
3. A model/dimension mismatch is a skip plus one counter, never an error that blocks the reply.
4. The embedding server is separate because the reply server loads Gemma 3 plus its vision projector and does not serve embeddings; one server, one model.
5. The search query embeds the last three context messages, so a follow-up question recalls what it follows.

## Target Modules & Interfaces

- **LLM**: `ILLMClient::embed`, `EmbeddingRequest`, `EmbeddingResponse`.
- **Memory**: `IMemoryStore::similar_messages`, `SearchHit` (in `core/storage`).
- **Tables**: `embeddings`.
- **Metrics/tests**: cosine ranking, dimension rejection, bounded candidate window, asynchronous failure isolation, empty-store search.

## Schema

Added to `state.sqlite3` ([Memory § Schema](../docs/MEMORY.md#schema)) by this phase's migration.

```sql
CREATE TABLE embeddings (
  message_row_id INTEGER PRIMARY KEY REFERENCES conversation_messages(id) ON DELETE CASCADE,
  model TEXT NOT NULL,
  dimension INTEGER NOT NULL CHECK(dimension > 0),
  vector BLOB NOT NULL,
  created_at TEXT NOT NULL
);
```

## Success Criteria

- [ ] The bot finds similar dialogues from the past.
- [ ] A relevant excerpt reaches the prompt within the budget.
- [ ] A model or dimension mismatch is rejected without breaking replies.
- [ ] A failed embedding is observable and never loses the stored message.
