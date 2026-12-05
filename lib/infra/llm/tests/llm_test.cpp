#include "core/llm/illm_client.hpp"

#include <catch2/catch_test_macros.hpp>

namespace aw::smlq_sfw::llm {

TEST_CASE("llm: stub compiles", "[llm]") {
    core::llm::ILLMClient* client = nullptr;
    REQUIRE(client == nullptr);
}

} // namespace aw::smlq_sfw::llm
