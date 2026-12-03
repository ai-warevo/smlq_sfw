#ifndef LLM_TTS_CLIENT_HPP
#define LLM_TTS_CLIENT_HPP

#include "core/llm/illm_client.hpp"

namespace aw::smlq_sfw::llm {

/* Piper TTS HTTP client (RC 1) */
class TtsClient : public core::llm::ITTSClient {
public:
    /* TODO: implement via net::HttpClient */
};

} // namespace aw::smlq_sfw::llm

#endif // LLM_TTS_CLIENT_HPP
