#ifndef LLM_COMFY_CLIENT_HPP
#define LLM_COMFY_CLIENT_HPP

#include "core/llm/illm_client.hpp"

namespace aw::smlq_sfw::llm {

/* ComfyUI HTTP client for /prompt, /history, /view (RC 1) */
class ComfyClient : public core::llm::IImageClient {
public:
    /* TODO: implement via net::HttpClient */
};

} // namespace aw::smlq_sfw::llm

#endif // LLM_COMFY_CLIENT_HPP
