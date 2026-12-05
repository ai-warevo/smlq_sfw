#include "app/env.hpp"

#include "test_env.hpp"

#include <catch2/catch_test_macros.hpp>

namespace app = aw::smlq_sfw::app;
namespace {
constexpr const char* kKey = "SMLQ_TEST_ENV_KEY";
} // namespace

TEST_CASE("app: get_env_or", "[app][env]") {
    smlq_test::unset_env(kKey);
    REQUIRE(app::get_env_or(kKey, "fb") == "fb");
    smlq_test::set_env(kKey, "value");
    REQUIRE(app::get_env_or(kKey, "fb") == "value");
    smlq_test::unset_env(kKey);
}
