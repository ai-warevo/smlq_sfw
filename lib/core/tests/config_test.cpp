#include "core/config.hpp"

#include <catch2/catch_test_macros.hpp>

#include <filesystem>

namespace aw::smlq_sfw::core {

TEST_CASE("config: valid full JSON is parsed", "[core][config]") {
    auto cfg = parse_config(R"({
        "log_level": "DEBUG",
        "telegram": {
            "api_id": 12345,
            "api_hash": "hash",
            "phone": "+100",
            "husband_user_id": 5000000000,
            "tdlib_db_path": "/db",
            "contact_rate": {"burst": 5, "refill_per_sec": 0.5},
            "outbound_rate": {"burst": 9, "refill_per_sec": 3}
        },
        "llm": {"endpoint": "http://x:1", "timeout_ms": 100},
        "metrics_bind": "0.0.0.0:1"
    })");
    REQUIRE(cfg);
    REQUIRE(cfg->log_level == "DEBUG");
    REQUIRE(cfg->telegram.api_id == 12345);
    REQUIRE(cfg->telegram.api_hash == "hash");
    REQUIRE(cfg->telegram.phone == "+100");
    REQUIRE(cfg->telegram.husband_user_id == 5000000000);
    REQUIRE(cfg->telegram.tdlib_db_path == "/db");
    REQUIRE(cfg->telegram.contact_rate.burst == 5.0);
    REQUIRE(cfg->telegram.contact_rate.refill_per_sec == 0.5);
    REQUIRE(cfg->telegram.outbound_rate.burst == 9.0);
    REQUIRE(cfg->llm.endpoint == "http://x:1");
    REQUIRE(cfg->metrics_bind == "0.0.0.0:1");
}

TEST_CASE("config: omitted keys keep defaults", "[core][config]") {
    const Config def;
    for (const char* text : {"{}", R"({"telegram": {"husband_user_id": 7}})"}) {
        auto cfg = parse_config(text);
        REQUIRE(cfg);
        REQUIRE(cfg->telegram.husband_rate.burst == def.telegram.husband_rate.burst);
        REQUIRE(cfg->telegram.outbound_rate.refill_per_sec == def.telegram.outbound_rate.refill_per_sec);
        REQUIRE(cfg->llm.timeout_ms == def.llm.timeout_ms);
        REQUIRE(cfg->storage.path == def.storage.path);
    }
}

TEST_CASE("config: malformed JSON is config_parse_fail", "[core][config]") {
    for (const char* text : {"", "{", "{\"a\":}", "not json"}) {
        auto cfg = parse_config(text);
        REQUIRE_FALSE(cfg);
        REQUIRE(cfg.error().code == ErrorCode::config_parse_fail);
    }
}

TEST_CASE("config: wrong types and out-of-range values are config_invalid", "[core][config]") {
    for (const char* text : {
             "[]",
             R"({"telegram": 5})",
             R"({"telegram": {"contact_rate": {"burst": "x", "refill_per_sec": 1}}})",
             R"({"telegram": {"contact_rate": {"burst": 7}}})", /* incomplete pair */
             R"({"telegram": {"contact_rate": {"burst": 0, "refill_per_sec": 1}}})",
             R"({"telegram": {"husband_rate": {"burst": 1, "refill_per_sec": -1}}})",
             R"({"telegram": {"outbound_rate": {"burst": 1, "refill_per_sec": 0}}})",
             R"({"telegram": {"husband_user_id": -1}})",
             R"({"llm": {"timeout_ms": 0}})",
             R"({"telemetry_enabled": "yes"})",
             R"({"log_level": "LOUD"})",
             R"({"metrics_bind": "9090"})",
             R"({"metrics_bind": ":9090"})",
             R"({"metrics_bind": "127.0.0.1:0"})",
             R"({"metrics_bind": "127.0.0.1:99999"})",
             R"({"metrics_bind": "127.0.0.1:80x"})",
             R"({"telegram": {"api_id": "abc"}})",
         }) {
        INFO(text);
        auto cfg = parse_config(text);
        REQUIRE_FALSE(cfg);
        REQUIRE(cfg.error().code == ErrorCode::config_invalid);
    }
}

TEST_CASE("config: metrics_bind is only checked while telemetry is enabled", "[core][config]") {
    REQUIRE(parse_config(R"({"telemetry_enabled": false, "metrics_bind": "garbage"})"));
    REQUIRE(parse_config(R"({"metrics_bind": "[::1]:9090"})"));
}

TEST_CASE("config: missing file is config_read_fail", "[core][config]") {
    auto cfg = load_config_file(std::filesystem::path("/nonexistent/smlq_config.json"));
    REQUIRE_FALSE(cfg);
    REQUIRE(cfg.error().code == ErrorCode::config_read_fail);
}

} // namespace aw::smlq_sfw::core
