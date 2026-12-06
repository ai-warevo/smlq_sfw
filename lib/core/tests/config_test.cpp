#include "core/config.hpp"

#include <catch2/catch_test_macros.hpp>

#include <fmt/core.h>
#include <nlohmann/json.hpp>

#include <filesystem>
#include <fstream>
#include <iterator>
#include <string>
#include <utility>
#include <vector>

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

TEST_CASE("config: llm accepts selected endpoint and model", "[core][config]") {
    auto parsed = parse_config(
        R"({"llm":{"endpoint":"http://llama-server-gpu:6969","model":"gemma-model.gguf","system_prompt":"Ты — тест."},"telegram":{"api_id":1,"api_hash":"abcdef0123456789abcdef0123456789","husband_user_id":1}})");
    REQUIRE(parsed);
    CHECK(parsed->llm.endpoint == "http://llama-server-gpu:6969");
    CHECK(parsed->llm.model == "gemma-model.gguf");
    CHECK(parsed->llm.system_prompt == "Ты — тест.");
}

TEST_CASE("config: llm.endpoint is an HTTP(S) base URL, model and system_prompt are non-empty", "[core][config]") {
    auto cfg = valid_config();
    for (const std::string endpoint : {"", "llama-server:6969", "http://server/path?token=x", "http://server/"}) {
        cfg.llm.endpoint = endpoint;
        REQUIRE(validate_config(cfg).starts_with("llm.endpoint"));
    }
    cfg.llm.endpoint = "https://llama-server:6969";
    cfg.llm.model.clear();
    REQUIRE(validate_config(cfg) == "llm.model must be non-empty");
    cfg.llm.model = "m.gguf";
    cfg.llm.system_prompt.clear();
    REQUIRE(validate_config(cfg) == "llm.system_prompt must be non-empty");
}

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
    REQUIRE(cfg->metrics_bind == "0.0.0.0:1");
}

/* Every default, against the literals README documents rather than against Config{} itself: this is the test that
   fails when a default changes without the README, config.json.example and this table changing with it. */
TEST_CASE("config: omitted keys keep the documented defaults", "[core][config]") {
    auto cfg = parse_config(
        R"({"telegram": {"api_id": 1, "api_hash": "abcdef0123456789abcdef0123456789", "husband_user_id": 7}})");
    REQUIRE(cfg);
    const auto& tg = cfg->telegram;
    REQUIRE(tg.husband_user_id == 7);
    REQUIRE(tg.phone.empty());                             /* QR login */
    REQUIRE(tg.proxy.empty());                             /* a direct connection */
    REQUIRE(tg.tdlib_db_key.empty());                      /* TDLib's published default key, with a Warn at start */
    REQUIRE(tg.tdlib_db_path == "/var/lib/smlq/tdlib_db"); /* the example's container path, on the state volume */
    REQUIRE(tg.auth_max_attempts == 3);
    REQUIRE(tg.connect_timeout_sec == 60);
    REQUIRE(tg.connect_attempts == 5);
    REQUIRE(tg.receive_failure_limit == 3);

    /* The documented quotas: a contact 3 then one every 3 s, the husband 20 then 2 a second; one reply per chat every
       3 s with a burst of 2; 20 outbound requests a minute. */
    REQUIRE(tg.contact_rate.burst == 3.0);
    REQUIRE(tg.contact_rate.refill_per_sec == 1.0 / 3.0);
    REQUIRE(tg.husband_rate.burst == 20.0);
    REQUIRE(tg.husband_rate.refill_per_sec == 2.0);
    REQUIRE(tg.message_rate.burst == 2.0);
    REQUIRE(tg.message_rate.refill_per_sec == 1.0 / 3.0);
    REQUIRE(tg.outbound_rate.burst == 20.0);
    REQUIRE(tg.outbound_rate.refill_per_sec == 20.0 / 60.0);

    REQUIRE(cfg->llm.endpoint == "http://llama-server-cpu:6969");
    REQUIRE(cfg->llm.model == "gemma-3-12b-it-abliterated.q4_k_m.gguf");
    /* The product's persona: the first and last lines as literals, and the full text against the constant the
       example is checked below to carry — so the C++ default, the example and this document cannot drift apart. */
    REQUIRE(cfg->llm.system_prompt.starts_with(
        "Ты — Саманта (Samantha Lambarquni), виртуальная жена пользователя в Telegram."));
    REQUIRE(cfg->llm.system_prompt.ends_with("в поле `reply`."));
    REQUIRE(cfg->llm.system_prompt == kDefaultSystemPrompt);
    REQUIRE_FALSE(cfg->llm.system_prompt.ends_with('\n'));
    REQUIRE(cfg->logging.level == "INFO");
    REQUIRE(cfg->logging.file == "smlq_sfw.log"); /* the working directory; the example moves it to the state volume */
    REQUIRE(cfg->logging.max_size_mb == 16);
    REQUIRE(cfg->logging.max_files == 3);
    REQUIRE(cfg->telemetry_enabled);
    REQUIRE(cfg->metrics_bind == "127.0.0.1:9090");
}

/* The example is the template an operator copies, so its values are the defaults, key for key — checked through the
   parser, so a value edited in the file without the struct (or the reverse) fails here. The three placeholders are
   the exception: they must be filled in, and logging.file is the one documented difference (the state volume instead
   of the working directory, README § Configuration). */
TEST_CASE("config: config.json.example carries the defaults", "[core][config]") {
    std::ifstream in(SMLQ_SFW_CONFIG_EXAMPLE);
    REQUIRE(in.is_open());
    nlohmann::json doc =
        nlohmann::json::parse(std::string{std::istreambuf_iterator<char>(in), std::istreambuf_iterator<char>()});
    doc.at("telegram").at("api_id") = 12345;
    doc.at("telegram").at("api_hash") = kValidHash;
    doc.at("telegram").at("husband_user_id") = 1;
    auto cfg = parse_config(doc.dump());
    REQUIRE(cfg);
    auto filled = valid_config();
    filled.logging.file = cfg->logging.file;
    REQUIRE(cfg->telegram.api_id == filled.telegram.api_id);
    REQUIRE(cfg->telegram.api_hash == filled.telegram.api_hash);
    REQUIRE(cfg->telegram.husband_user_id == filled.telegram.husband_user_id);
    REQUIRE(cfg->telegram.phone == filled.telegram.phone);
    REQUIRE(cfg->telegram.tdlib_db_path == filled.telegram.tdlib_db_path);
    REQUIRE(cfg->telegram.tdlib_db_key == filled.telegram.tdlib_db_key);
    REQUIRE(cfg->telegram.auth_max_attempts == filled.telegram.auth_max_attempts);
    REQUIRE(cfg->telegram.connect_timeout_sec == filled.telegram.connect_timeout_sec);
    REQUIRE(cfg->telegram.connect_attempts == filled.telegram.connect_attempts);
    REQUIRE(cfg->telegram.receive_failure_limit == filled.telegram.receive_failure_limit);
    REQUIRE(cfg->telegram.proxy == filled.telegram.proxy);
    REQUIRE(cfg->telegram.contact_rate.burst == filled.telegram.contact_rate.burst);
    REQUIRE(cfg->telegram.contact_rate.refill_per_sec == filled.telegram.contact_rate.refill_per_sec);
    REQUIRE(cfg->telegram.husband_rate.burst == filled.telegram.husband_rate.burst);
    REQUIRE(cfg->telegram.husband_rate.refill_per_sec == filled.telegram.husband_rate.refill_per_sec);
    REQUIRE(cfg->telegram.message_rate.burst == filled.telegram.message_rate.burst);
    REQUIRE(cfg->telegram.message_rate.refill_per_sec == filled.telegram.message_rate.refill_per_sec);
    REQUIRE(cfg->telegram.outbound_rate.burst == filled.telegram.outbound_rate.burst);
    REQUIRE(cfg->telegram.outbound_rate.refill_per_sec == filled.telegram.outbound_rate.refill_per_sec);
    CHECK(cfg->llm.endpoint == filled.llm.endpoint);
    CHECK(cfg->llm.model == filled.llm.model);
    /* The example carries the persona as one JSON string with \n escapes; parsed, it must be the default byte for
       byte — a typo in either copy fails here rather than silently changing the character. */
    CHECK(cfg->llm.system_prompt == filled.llm.system_prompt);
    REQUIRE(cfg->logging.level == filled.logging.level);
    REQUIRE(cfg->logging.max_size_mb == filled.logging.max_size_mb);
    REQUIRE(cfg->logging.max_files == filled.logging.max_files);
    REQUIRE(cfg->telemetry_enabled == filled.telemetry_enabled);
    REQUIRE(cfg->metrics_bind == filled.metrics_bind);
}

/* nlohmann skips a key it is not told to read, which would turn a typo or a setting this build no longer has into
   the default, in silence. Every object is checked against the keys its macro parses; the message names the key by
   its dot path and never echoes the value, which may be a secret. */
TEST_CASE("config: an unknown key is rejected by name, never ignored", "[core][config]") {
    const std::string creds = R"("api_id": 1, "api_hash": "abcdef0123456789abcdef0123456789", "husband_user_id": 1)";
    const std::string telegram = R"({"telegram": {)" + creds + "}}";
    const std::vector<std::pair<std::string, std::string>> cases{
        {R"({"memory": {"db_path": "x"}})", "memory"},              /* a section this build does not read */
        {R"({"llm": {"endpoints": "http://x"}})", "llm.endpoints"}, /* a typo inside a known section */
        {R"({"llm": {"system_promt": "x"}})", "llm.system_promt"},
        {R"({"telegram": {"nmae": "x", )" + creds + "}}", "telegram.nmae"},
        {R"({"telegram": {"contact_rate": {"burst": 1, "refill_per_sec": 1, "burts": 2}, )" + creds + "}}",
         "telegram.contact_rate.burts"},
        {R"({"logging": {"level": "INFO", "flie": "x"}, "telegram": {)" + creds + "}}", "logging.flie"},
        {R"({"metrcs_bind": "127.0.0.1:9090", "telegram": {)" + creds + "}}", "metrcs_bind"},
        /* A secret in an unknown key is named by the key, never by its value. */
        {R"({"telegram": {"api_hash_secret_backup": "topsecret", )" + creds + "}}", "telegram.api_hash_secret_backup"},
    };
    for (const auto& [json, key] : cases) {
        INFO(json);
        auto cfg = parse_config(json);
        REQUIRE_FALSE(cfg);
        REQUIRE(cfg.error().code == ErrorCode::config_invalid);
        REQUIRE(cfg.error().message == fmt::format("unknown key '{}'", key));
        REQUIRE_FALSE(cfg.error().message.contains("topsecret"));
    }
    REQUIRE(parse_config(telegram)); /* the same document without the stray key is valid */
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

TEST_CASE("config: out-of-range values are rejected", "[core][config][RULE-RATE-00]") {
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
    /* The credential rule, not an unknown-key error: the key check runs first, so a key left in the example after
       its field left the struct is reported here, by the test that reads the real file. */
    REQUIRE(cfg.error().message == "telegram.api_id must be > 0");
    REQUIRE_FALSE(cfg.error().message.contains("YOUR_API_HASH"));
}

TEST_CASE("config: missing file is config_read_fail", "[core][config]") {
    auto cfg = load_config_file(std::filesystem::path("/nonexistent/smlq_config.json"));
    REQUIRE_FALSE(cfg);
    REQUIRE(cfg.error().code == ErrorCode::config_read_fail);
}

} // namespace aw::smlq_sfw::core
