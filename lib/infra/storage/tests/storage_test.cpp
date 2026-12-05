#include "core/storage/imemory_store.hpp"

#include <catch2/catch_test_macros.hpp>

namespace aw::smlq_sfw::storage {

TEST_CASE("storage: stub compiles", "[storage]") {
    core::storage::IMemoryStore* store = nullptr;
    REQUIRE(store == nullptr);
}

} // namespace aw::smlq_sfw::storage
