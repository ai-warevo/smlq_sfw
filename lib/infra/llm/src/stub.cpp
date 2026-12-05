/* clang-tidy analyses a header only through a translation unit that includes it: this one compiles the module's
   public headers into the lint tree. */
#include "llm/comfy_client.hpp"
#include "llm/llama_client.hpp"
#include "llm/tts_client.hpp"
