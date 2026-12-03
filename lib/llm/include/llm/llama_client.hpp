#ifndef LLM_LLAMA_CLIENT_HPP
#define LLM_LLAMA_CLIENT_HPP

#include "core/llm/illm_client.hpp"

namespace aw::smlq_sfw::llm {

/* llama.cpp HTTP client for /v1/chat/completions and /v1/embeddings (Alpha 2) */
class LlamaClient : public core::llm::ILLMClient {
public:
    /* TODO: implement via net::HttpClient */
};

} // namespace aw::smlq_sfw::llm

#endif // LLM_LLAMA_CLIENT_HPP
