#include "core/config.hpp"

#include <catch2/catch_approx.hpp>
#include <catch2/catch_test_macros.hpp>

#include <filesystem>
#include <fstream>
#include <iterator>
#include <string>

namespace aw::smlq_sfw::core {

namespace {

constexpr const char* kValidHash = "abcdef0123456789abcdef0123456789";

/* Valid credentials only; every other field keeps its default. Tests flip one field and call validate_config(). */
Config valid_config() {
    Config cfg;
    cfg.telegram.api_id = 12345;
    cfg.telegram.api_hash = kValidHash;
    cfg.telegram.husband_user_id = 1;
    return cfg;
}

} // namespace

TEST_CASE("config: valid full JSON is parsed", "[core][config]") {
    auto cfg = parse_config(R"({
        "logging": {"level": "DEBUG", "file": "/var/log/smlq/service.log", "max_size_mb": 8, "max_files": 5},
        "telegram": {
            "api_id": 12345,
            "api_hash": "abcdef0123456789abcdef0123456789",
            "phone": "+15551234567",
            "husband_user_id": 5000000000,
            "tdlib_db_path": "/db",
            "auth_max_attempts": 5,
            "contact_rate": {"burst": 5, "refill_per_sec": 0.5},
            "message_rate": {"burst": 4, "refill_per_sec": 2},
            "outbound_rate": {"burst": 9, "refill_per_sec": 3}
        },
        "llm": {"endpoint": "http://x:1", "timeout_ms": 100},
        "metrics_bind": "0.0.0.0:1"
    })");
    REQUIRE(cfg);
    REQUIRE(cfg->logging.level == "DEBUG");
    REQUIRE(cfg->logging.file == "/var/log/smlq/service.log");
    REQUIRE(cfg->logging.max_size_mb == 8);
    REQUIRE(cfg->logging.max_files == 5);
    REQUIRE(cfg->telegram.api_id == 12345);
    REQUIRE(cfg->telegram.api_hash == kValidHash);
    REQUIRE(cfg->telegram.phone == "+15551234567");
    REQUIRE(cfg->telegram.husband_user_id == 5000000000);
    REQUIRE(cfg->telegram.tdlib_db_path == "/db");
    REQUIRE(cfg->telegram.auth_max_attempts == 5);
    REQUIRE(cfg->telegram.contact_rate.burst == 5.0);
    REQUIRE(cfg->telegram.contact_rate.refill_per_sec == 0.5);
    REQUIRE(cfg->telegram.message_rate.burst == 4.0);
    REQUIRE(cfg->telegram.message_rate.refill_per_sec == 2.0);
    REQUIRE(cfg->telegram.outbound_rate.burst == 9.0);
    REQUIRE(cfg->llm.endpoint == "http://x:1");
    REQUIRE(cfg->metrics_bind == "0.0.0.0:1");
}

TEST_CASE("config: omitted keys keep defaults", "[core][config]") {
    const Config def;
    auto cfg = parse_config(
        R"({"telegram": {"api_id": 1, "api_hash": "abcdef0123456789abcdef0123456789", "husband_user_id": 7}})");
    REQUIRE(cfg);
    REQUIRE(cfg->telegram.husband_user_id == 7);
    REQUIRE(cfg->telegram.husband_rate.burst == def.telegram.husband_rate.burst);
    REQUIRE(cfg->telegram.outbound_rate.refill_per_sec == def.telegram.outbound_rate.refill_per_sec);
    REQUIRE(cfg->llm.timeout_ms == def.llm.timeout_ms);
    REQUIRE(cfg->storage.path == def.storage.path);
    /* The log file: smlq_sfw.log in the working directory, 16 MB, three rotated files kept. */
    REQUIRE(cfg->logging.level == "INFO");
    REQUIRE(cfg->logging.file == "smlq_sfw.log");
    REQUIRE(cfg->logging.max_size_mb == 16);
    REQUIRE(cfg->logging.max_files == 3);

    /* The documented quotas: one reply per chat every 3 s with a burst of 2, 20 outbound requests a minute. */
    REQUIRE(cfg->telegram.message_rate.burst == 2.0);
    REQUIRE(cfg->telegram.message_rate.refill_per_sec == Catch::Approx(1.0 / 3.0));
    REQUIRE(cfg->telegram.outbound_rate.burst == 20.0);
    REQUIRE(cfg->telegram.outbound_rate.refill_per_sec == Catch::Approx(20.0 / 60.0));
}

TEST_CASE("config: malformed JSON is config_parse_fail", "[core][config]") {
    for (const char* text : {"", "{", "{\"a\":}", "not json"}) {
        auto cfg = parse_config(text);
        REQUIRE_FALSE(cfg);
        REQUIRE(cfg.error().code == ErrorCode::config_parse_fail);
    }
}

TEST_CASE("config: wrong types are config_invalid", "[core][config]") {
    /* nlohmann rejects these before validation runs, so no credentials are needed. */
    for (const char* text : {
             "[]",
             R"({"telegram": 5})",
             R"({"telegram": {"contact_rate": {"burst": "x", "refill_per_sec": 1}}})",
             R"({"telegram": {"contact_rate": {"burst": 7}}})", /* incomplete pair */
             R"({"telemetry_enabled": "yes"})",
             R"({"telegram": {"api_id": "abc"}})",
         }) {
        INFO(text);
        auto cfg = parse_config(text);
        REQUIRE_FALSE(cfg);
        REQUIRE(cfg.error().code == ErrorCode::config_invalid);
    }
}

TEST_CASE("config: api_id must be > 0", "[core][config]") {
    for (const int api_id : {0, -1}) {
        auto cfg = valid_config();
        cfg.telegram.api_id = api_id;
        REQUIRE(validate_config(cfg) == "telegram.api_id must be > 0");
    }
}

TEST_CASE("config: api_hash must be 32 hexadecimal characters", "[core][config]") {
    for (const char* hash : {"", "abcd1234", "aaaaaaaaaaaaaaaaaaaaaaaaaaaaaaa" /* 31 */, "YOUR_API_HASH",
                             "abcdef0123456789abcdef01234567890" /* 33 */}) {
        auto cfg = valid_config();
        cfg.telegram.api_hash = hash;
        REQUIRE(validate_config(cfg) == "telegram.api_hash must be 32 hexadecimal characters");
    }
    auto cfg = valid_config();
    cfg.telegram.api_hash = "ABCDEF0123456789ABCDEF0123456789";
    REQUIRE(validate_config(cfg).empty());
}

/* The number is the login choice as much as a credential: empty means QR, and a set one must be in the shape Telegram
 * takes as written. Rejected by name, never by value. */
TEST_CASE("config: telegram.phone is an international number or empty, never echoed", "[core][config]") {
    for (const char* phone : {"+15551234567", "+7123456", "+123456789012345" /* 15 digits, the E.164 ceiling */}) {
        auto cfg = valid_config();
        cfg.telegram.phone = phone;
        INFO(phone);
        REQUIRE(validate_config(cfg).empty());
    }

    auto cfg = valid_config();
    cfg.telegram.phone = ""; /* empty is the default: log in by QR */
    REQUIRE(validate_config(cfg).empty());

    for (const char* phone : {
             "15551234567",       /* no country-code sign */
             "+1 555 123 4567",   /* separators: the number is sent as written */
             "+04915551234567",   /* a trunk prefix inside the country code */
             "+1555",             /* too short to be a number */
             "+1555123456789012", /* 16 digits */
             "+1555call",         /* not a number */
         }) {
        INFO(phone);
        cfg = valid_config();
        cfg.telegram.phone = phone;
        const auto message = validate_config(cfg);
        REQUIRE(message.starts_with("telegram.phone"));
        REQUIRE_FALSE(message.contains("555"));
    }
}

TEST_CASE("config: husband_user_id must be > 0", "[core][config]") {
    for (const UserId id : {UserId{0}, UserId{-1}}) {
        auto cfg = valid_config();
        cfg.telegram.husband_user_id = id;
        REQUIRE(validate_config(cfg) == "telegram.husband_user_id must be > 0");
    }
}

TEST_CASE("config: tdlib_db_path must be non-empty", "[core][config]") {
    auto cfg = valid_config();
    cfg.telegram.tdlib_db_path = "";
    REQUIRE(validate_config(cfg) == "telegram.tdlib_db_path must be non-empty");
}

TEST_CASE("config: out-of-range values are rejected", "[core][config]") {
    auto cfg = valid_config();
    cfg.telegram.contact_rate.burst = 0;
    REQUIRE(validate_config(cfg) == "telegram.contact_rate.burst must be > 0");

    cfg = valid_config();
    cfg.telegram.husband_rate.refill_per_sec = -1;
    REQUIRE(validate_config(cfg) == "telegram.husband_rate.refill_per_sec must be > 0");

    cfg = valid_config();
    cfg.telegram.message_rate.burst = 0;
    REQUIRE(validate_config(cfg) == "telegram.message_rate.burst must be > 0");

    cfg = valid_config();
    cfg.telegram.outbound_rate.refill_per_sec = 0;
    REQUIRE(validate_config(cfg) == "telegram.outbound_rate.refill_per_sec must be > 0");

    cfg = valid_config();
    cfg.llm.timeout_ms = 0;
    REQUIRE(validate_config(cfg) == "llm.timeout_ms must be > 0");

    cfg = valid_config();
    cfg.tts.timeout_ms = 0;
    REQUIRE(validate_config(cfg) == "tts.timeout_ms must be > 0");

    cfg = valid_config();
    cfg.image.timeout_ms = 0;
    REQUIRE(validate_config(cfg) == "image.timeout_ms must be > 0");

    cfg = valid_config();
    cfg.telegram.auth_max_attempts = 0;
    REQUIRE(validate_config(cfg) == "telegram.auth_max_attempts must be > 0");

    cfg = valid_config();
    cfg.logging.level = "LOUD";
    REQUIRE(validate_config(cfg).contains("logging.level"));

    cfg = valid_config();
    cfg.logging.max_size_mb = 0;
    REQUIRE(validate_config(cfg) == "logging.max_size_mb must be > 0");

    cfg = valid_config();
    cfg.logging.max_files = -1;
    REQUIRE(validate_config(cfg) == "logging.max_files must be > 0");
}

/* The one table of level names. Parsing is case-insensitive so `debug`, `Debug` and `TRACE` all take effect; an
   unrecognised value is rejected by validate_config() by name instead of falling back to Info, which would run
   the operator's DEBUG as INFO and lose the reproduction they were after. */
TEST_CASE("config: log level parses case-insensitively and unknown text is rejected, never defaulted",
          "[core][config]") {
    SECTION("the six names, in any case") {
        REQUIRE(parse_log_level("TRACE") == LogLevel::Trace);
        REQUIRE(parse_log_level("debug") == LogLevel::Debug);
        REQUIRE(parse_log_level("Debug") == LogLevel::Debug);
        REQUIRE(parse_log_level("INFO") == LogLevel::Info);
        REQUIRE(parse_log_level("warn") == LogLevel::Warn);
        REQUIRE(parse_log_level("WaRn") == LogLevel::Warn);
        REQUIRE(parse_log_level("error") == LogLevel::Error);
        REQUIRE(parse_log_level("CRITICAL") == LogLevel::Critical);
        REQUIRE(parse_log_level("critical") == LogLevel::Critical);
    }
    SECTION("the names an operator might reasonably type, and emptiness") {
        REQUIRE_FALSE(parse_log_level("WARNING").has_value());
        REQUIRE_FALSE(parse_log_level("FATAL").has_value());
        REQUIRE_FALSE(parse_log_level("verbose").has_value());
        REQUIRE_FALSE(parse_log_level("").has_value());
        REQUIRE_FALSE(parse_log_level(" INFO").has_value()); /* no trimming: the config value is exact */
    }
    SECTION("validation follows the parser: mixed case passes, WARNING is an error naming the value") {
        auto cfg = valid_config();
        cfg.logging.level = "debug";
        REQUIRE(validate_config(cfg).empty());
        cfg.logging.level = "WARNING";
        REQUIRE(validate_config(cfg).contains("logging.level"));
        REQUIRE(validate_config(cfg).contains("WARNING"));
    }
    SECTION("the canonical name is what a record of the effective level prints") {
        REQUIRE(log_level_name(LogLevel::Trace) == "TRACE");
        REQUIRE(log_level_name(LogLevel::Info) == "INFO");
        REQUIRE(log_level_name(LogLevel::Critical) == "CRITICAL");
    }
}

TEST_CASE("config: metrics_bind is only checked while telemetry is enabled", "[core][config]") {
    auto cfg = valid_config();
    cfg.telemetry_enabled = false;
    cfg.metrics_bind = "garbage";
    REQUIRE(validate_config(cfg).empty());

    for (const char* bind : {"9090", ":9090", "127.0.0.1:0", "127.0.0.1:99999", "127.0.0.1:80x"}) {
        cfg = valid_config();
        cfg.metrics_bind = bind;
        REQUIRE(validate_config(cfg).contains("metrics_bind"));
    }

    cfg = valid_config();
    cfg.metrics_bind = "[::1]:9090";
    REQUIRE(validate_config(cfg).empty());
}

TEST_CASE("config: proxy share links parse into server, port and type", "[core][config]") {
    const auto mtproto =
        parse_proxy_link("tg://proxy?server=127.0.0.1&port=1042&secret=dd00112233445566778899aabbccddeeff");
    REQUIRE(mtproto);
    REQUIRE(mtproto->kind == ProxyConfig::Kind::mtproto);
    REQUIRE(mtproto->server == "127.0.0.1");
    REQUIRE(mtproto->port == 1042);
    REQUIRE(mtproto->secret == "dd00112233445566778899aabbccddeeff");

    /* The https://t.me/ form Telegram apps share, percent-encoded credentials, and arguments in another order. */
    const auto socks = parse_proxy_link("https://t.me/socks?port=1080&pass=p%3Ass&user=a%20b&server=proxy.example.com");
    REQUIRE(socks);
    REQUIRE(socks->kind == ProxyConfig::Kind::socks5);
    REQUIRE(socks->server == "proxy.example.com");
    REQUIRE(socks->port == 1080);
    REQUIRE(socks->username == "a b");
    REQUIRE(socks->password == "p:ss");

    const auto anonymous = parse_proxy_link("tg://socks?server=proxy.example.com&port=1080");
    REQUIRE(anonymous);
    REQUIRE(anonymous->username.empty());
    REQUIRE(anonymous->password.empty());
}

TEST_CASE("config: a malformed proxy link is rejected by name without echoing it", "[core][config]") {
    for (const char* link : {
             "127.0.0.1:1042",
             "socks5://server?secret=topsecret", /* not a Telegram link */
             "tg://prox?server=x&port=1&secret=topsecret",
             "tg://proxy?server=127.0.0.1&secret=topsecret", /* no port */
             "tg://proxy?port=1042&secret=topsecret",        /* no server */
             "tg://proxy?server=127.0.0.1&port=0&secret=topsecret",
             "tg://proxy?server=127.0.0.1&port=65536&secret=topsecret",
             "tg://proxy?server=127.0.0.1&port=1042", /* MTProto without a secret */
             "tg://socks?server=x&port=topsecret",
         }) {
        INFO(link);
        auto cfg = valid_config();
        cfg.telegram.proxy = link;
        const auto message = validate_config(cfg);
        REQUIRE(message.starts_with("telegram.proxy"));
        REQUIRE_FALSE(message.contains("topsecret"));
    }

    auto cfg = valid_config();
    cfg.telegram.proxy = "";
    REQUIRE(validate_config(cfg).empty()); /* empty is a direct connection */
}

TEST_CASE("config: tdlib_db_key is hex-decoded to the bytes TDLib takes, upper case included", "[core][config]") {
    /* 16 bytes: 0x00..0x0f, so every nibble and the NUL byte go through. */
    auto key = parse_tdlib_db_key("000102030405060708090a0b0c0d0e0f");
    REQUIRE(key);
    REQUIRE(key->size() == 16);
    REQUIRE(*key == std::string("\x00\x01\x02\x03\x04\x05\x06\x07\x08\x09\x0a\x0b\x0c\x0d\x0e\x0f", 16));
    auto upper = parse_tdlib_db_key("0A1B2C3D4E5F60718293A4B5C6D7E8F9");
    REQUIRE(upper);
    REQUIRE(*upper == std::string("\x0a\x1b\x2c\x3d\x4e\x5f\x60\x71\x82\x93\xa4\xb5\xc6\xd7\xe8\xf9", 16));

    /* The JSON carries the hex text as written; the channel decodes it. */
    auto cfg = parse_config(R"({"telegram": {"api_id": 1, "api_hash": "abcdef0123456789abcdef0123456789",
                                   "husband_user_id": 7, "tdlib_db_key": "000102030405060708090a0b0c0d0e0f"}})");
    REQUIRE(cfg);
    REQUIRE(cfg->telegram.tdlib_db_key == "000102030405060708090a0b0c0d0e0f");
}

TEST_CASE("config: a malformed tdlib_db_key is rejected by name without echoing it", "[core][config]") {
    for (const char* key : {
             "leaky0a1b2c3d4e5f60718293a4b5c6d7e8", /* odd length */
             "leakyzz3d4e5f60718293a4b5c6d7e8f9",   /* not a digit */
             "leaky",                               /* too short */
             "0x0a1b2c3d4e5f60718293a4b5c6d7e8f9",  /* a prefix is not hex */
         }) {
        INFO(key);
        auto cfg = valid_config();
        cfg.telegram.tdlib_db_key = key;
        const auto message = validate_config(cfg);
        REQUIRE(message.starts_with("telegram.tdlib_db_key"));
        REQUIRE_FALSE(message.contains("leaky"));
    }

    auto cfg = valid_config();
    cfg.telegram.tdlib_db_key = ""; /* empty: TDLib's default key, the channel warns about it */
    REQUIRE(validate_config(cfg).empty());
    cfg.telegram.tdlib_db_key = "0a1b2c3d4e5f60718293a4b5c6d7e8f9"; /* exactly the floor */
    REQUIRE(validate_config(cfg).empty());
}

TEST_CASE("config: config.json.example is rejected by name without echoing the placeholder", "[core][config]") {
    std::ifstream in(SMLQ_SFW_CONFIG_EXAMPLE);
    REQUIRE(in.is_open());
    const std::string text{std::istreambuf_iterator<char>(in), std::istreambuf_iterator<char>()};

    auto cfg = parse_config(text);
    REQUIRE_FALSE(cfg);
    REQUIRE(cfg.error().code == ErrorCode::config_invalid);
    REQUIRE(cfg.error().message == "telegram.api_id must be > 0");
    REQUIRE_FALSE(cfg.error().message.contains("YOUR_API_HASH"));
}

TEST_CASE("config: missing file is config_read_fail", "[core][config]") {
    auto cfg = load_config_file(std::filesystem::path("/nonexistent/smlq_config.json"));
    REQUIRE_FALSE(cfg);
    REQUIRE(cfg.error().code == ErrorCode::config_read_fail);
}

} // namespace aw::smlq_sfw::core
