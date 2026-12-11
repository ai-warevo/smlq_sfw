/** @file config_validation_test.cpp validate_config() field by field: every credential, bound and link rejected
    by name, never by value; the parsing-level rejections it builds on are in config_test.cpp. */

#include "core/config.hpp"

#include <catch2/catch_test_macros.hpp>

#include <fmt/core.h>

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

/* A document with the given metrics_bind over valid credentials. */
std::string bind_json(const std::string& bind) {
    return R"({"metrics_bind":")" + bind + R"(","telegram":{"api_id":1,"api_hash":")" + kValidHash +
           R"(","husband_user_id":1}})";
}

} // namespace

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
        {R"({"http_mock": {"endpint": "http://x"}})", "http_mock.endpint"},
        {R"({"telegram": {"nmae": "x", )" + creds + "}}", "telegram.nmae"},
        {R"({"telegram": {"contact_rate": {"burst": 1, "refill_per_sec": 1, "burts": 2}, )" + creds + "}}",
         "telegram.contact_rate.burts"},
        {R"({"logging": {"level": "INFO", "flie": "x"}, "telegram": {)" + creds + "}}", "logging.flie"},
        {R"({"metrcs_bind": "127.0.0.1:9090", "telegram": {)" + creds + "}}", "metrcs_bind"},
        {R"({"llm": {"tools": {"max_round": 4}}} )", "llm.tools.max_round"}, /* a typo inside a nested section */
        {R"({"quiet_hours": {"strt": "22:00"}, "telegram": {)" + creds + "}}", "quiet_hours.strt"},
        {R"({"proactive": {"enable": true}, "telegram": {)" + creds + "}}", "proactive.enable"},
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

TEST_CASE("config: storage.path is required and retention_days must be positive", "[core][config]") {
    auto empty = valid_config();
    empty.storage.path.clear();
    REQUIRE(validate_config(empty) == "storage.path must be non-empty");

    auto zero = valid_config();
    zero.storage.retention_days = 0;
    REQUIRE(validate_config(zero) == "storage.retention_days must be > 0");

    auto negative = valid_config();
    negative.storage.retention_days = -1;
    REQUIRE(validate_config(negative) == "storage.retention_days must be > 0");

    auto trace_zero = valid_config();
    trace_zero.storage.trace_retention_days = 0;
    REQUIRE(validate_config(trace_zero) == "storage.trace_retention_days must be > 0");

    auto trace_negative = valid_config();
    trace_negative.storage.trace_retention_days = -1;
    REQUIRE(validate_config(trace_negative) == "storage.trace_retention_days must be > 0");
}

/* A floor outside the schema's own 0..1 is a typo, caught at start rather than recalled as "everything" or
   "nothing" at reply time. */
TEST_CASE("config: facts.min_confidence is the schema's 0..1", "[core][config]") {
    auto cfg = valid_config();
    cfg.facts.min_confidence = 0.0;
    REQUIRE(validate_config(cfg).empty());
    cfg.facts.min_confidence = 1.0;
    REQUIRE(validate_config(cfg).empty());
    cfg.facts.min_confidence = -0.1;
    REQUIRE(validate_config(cfg) == "facts.min_confidence must be in 0..1");
    cfg.facts.min_confidence = 1.5;
    REQUIRE(validate_config(cfg) == "facts.min_confidence must be in 0..1");
}

/* The window is the one setting written as text, so the parse is the check: one spelling, a real time of day, and a
   window with a length. A message that names the key is what an operator can act on. */
TEST_CASE("config: quiet_hours is a HH:MM window with a length", "[core][config]") {
    const auto with_window = [](const std::string& start, const std::string& end) {
        return R"({"telegram": {"api_id": 1, "api_hash": "abcdef0123456789abcdef0123456789", "husband_user_id": 1},
                   "quiet_hours": {"start": )" +
               start + R"(, "end": )" + end + "}}";
    };
    for (const auto& [start, end] : std::vector<std::pair<std::string, std::string>>{
             {R"("8:00")", R"("22:00")"},     /* one digit: the file says two */
             {R"("24:00")", R"("08:00")"},    /* no 24th hour */
             {R"("22:60")", R"("08:00")"},    /* no 60th minute */
             {R"("22:00:00")", R"("08:00")"}, /* seconds are not part of a window */
             {R"(" 22:00")", R"("08:00")"},   /* the colon and the digits, nothing else */
             {R"(2200)", R"("08:00")"},       /* not a string */
             {R"("22:00")", R"("22:00")"},    /* a window with no length */
         }) {
        INFO(start);
        INFO(end);
        auto cfg = parse_config(with_window(start, end));
        REQUIRE_FALSE(cfg);
        REQUIRE(cfg.error().code == ErrorCode::config_invalid);
        /* The key, by its dot path — a wrong type keeps the decoder's own "wrong field type: …" prefix. */
        REQUIRE(cfg.error().message.contains("quiet_hours.start"));
    }
    /* The window that wraps midnight is the shipped one, and a window that does not is legal too. */
    REQUIRE(parse_config(with_window(R"("22:00")", R"("08:00")")));
    REQUIRE(parse_config(with_window(R"("01:30")", R"("05:00")")));
}

TEST_CASE("config: the proactive bounds are whole numbers and not negative", "[core][config]") {
    const std::string creds = R"("api_id": 1, "api_hash": "abcdef0123456789abcdef0123456789", "husband_user_id": 1)";
    /* A fraction is a typo the decoder would truncate, so it is refused while the document is still JSON. */
    auto fractional = parse_config(R"({"telegram": {)" + creds + R"(}, "proactive": {"cooldown_hours": 6.5}})");
    REQUIRE_FALSE(fractional);
    REQUIRE(fractional.error().code == ErrorCode::config_invalid);
    REQUIRE(fractional.error().message == "proactive.cooldown_hours must be an integer (no fraction or exponent)");

    /* 0 is a legal value for both — no cooldown, and never — and only a negative one is a typo. */
    auto cfg = valid_config();
    cfg.proactive.cooldown_hours = 0;
    cfg.proactive.daily_budget = 0;
    REQUIRE(validate_config(cfg).empty());

    cfg.proactive.cooldown_hours = -1;
    REQUIRE(validate_config(cfg) == "proactive.cooldown_hours must be >= 0");

    cfg = valid_config();
    cfg.proactive.daily_budget = -1;
    REQUIRE(validate_config(cfg) == "proactive.daily_budget must be >= 0");
}

/* The media section's three caps, the one address and seeing's two switches: an empty endpoint is the feature off (no
   rule at all), and a written one must be the same base URL llm.endpoint is, refused by key and never echoed. */
TEST_CASE("config: the media caps, the transcriber's address and seeing's switches",
          "[core][config][RULE-CHAT-13][RULE-CHAT-14]") {
    const std::string creds = R"("api_id": 1, "api_hash": "abcdef0123456789abcdef0123456789", "husband_user_id": 1)";
    const auto parse = [&creds](const std::string& media) {
        return parse_config(R"({"telegram": {)" + creds + R"(}, "media": )" + media + "}");
    };

    /* The defaults: the feature is off until an operator names a server, and the documented caps are in place. */
    auto cfg = valid_config();
    REQUIRE(cfg.media.transcription.endpoint.empty());
    REQUIRE(cfg.media.max_file_bytes == 20971520U);
    REQUIRE(cfg.media.voice_max_seconds == 300);
    REQUIRE(validate_config(cfg).empty());
    /* Seeing needs no address — the reply model describes the image — so its defaults are a switch that is on, a
       contact's images left alone, and the documented 20 MiB cap. */
    REQUIRE(cfg.media.vision_enabled);
    REQUIRE_FALSE(cfg.media.analyse_contacts);
    REQUIRE(cfg.media.max_image_bytes == 20971520U);

    /* A named endpoint is checked as a base URL; the rule names the key and not the text. Hearing is on only when both
       the address and the model are named: a request that names no model is one the service cannot answer. */
    auto named = parse(R"({"transcription": {"endpoint": "http://speech:8000", "model": "whisper-small"}})");
    REQUIRE(named);
    REQUIRE(named->media.transcription.endpoint == "http://speech:8000");
    REQUIRE(named->media.transcription.model == "whisper-small");

    auto unmodelled = parse(R"({"transcription": {"endpoint": "http://speech:8000"}})");
    REQUIRE_FALSE(unmodelled);
    REQUIRE(unmodelled.error().code == ErrorCode::config_invalid);
    REQUIRE(unmodelled.error().message == "media.transcription.model must be non-empty");

    /* A model with no endpoint is hearing off with a leftover: it is never sent, so it is not refused. */
    auto idle_model = parse(R"({"transcription": {"model": "whisper-small"}})");
    REQUIRE(idle_model);
    REQUIRE(idle_model->media.transcription.endpoint.empty());

    auto bad = parse(R"({"transcription": {"endpoint": "speech:8000/v1", "model": "m"}})");
    REQUIRE_FALSE(bad);
    REQUIRE(bad.error().code == ErrorCode::config_invalid);
    REQUIRE(bad.error().message.starts_with("media.transcription.endpoint "));
    REQUIRE_FALSE(bad.error().message.contains("speech:8000"));

    /* 0 is not a cap: the off switch is the empty endpoint, so a zero is a typo and is refused while still JSON. */
    auto zero = parse(R"({"voice_max_seconds": 0})");
    REQUIRE_FALSE(zero);
    REQUIRE(zero.error().code == ErrorCode::config_invalid);
    REQUIRE(zero.error().message.contains("media.voice_max_seconds"));

    auto zero_bytes = parse(R"({"max_file_bytes": 0})");
    REQUIRE_FALSE(zero_bytes);
    REQUIRE(zero_bytes.error().message.contains("media.max_file_bytes"));

    /* The image cap is a cap in the same sense: 0 is a typo, refused while still JSON, because seeing's off switch
       is `vision_enabled`. */
    auto zero_image = parse(R"({"max_image_bytes": 0})");
    REQUIRE_FALSE(zero_image);
    REQUIRE(zero_image.error().code == ErrorCode::config_invalid);
    REQUIRE(zero_image.error().message.contains("media.max_image_bytes"));

    auto switches = parse(R"({"vision_enabled": false, "analyse_contacts": true})");
    REQUIRE(switches);
    REQUIRE_FALSE(switches->media.vision_enabled);
    REQUIRE(switches->media.analyse_contacts);

    /* A wrong key is named by its dot path, the nested section included. */
    auto typo = parse(R"({"transcription": {"endpiont": "http://speech:8000"}})");
    REQUIRE_FALSE(typo);
    REQUIRE(typo.error().message == "unknown key 'media.transcription.endpiont'");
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

/* The bind address is a type (core::MetricsBind) now, so it is checked when the document is decoded — with telemetry
   off too, where a typo would otherwise sit until the setting was switched back on. */
TEST_CASE("config: metrics_bind is host:port with a port in 1-65535, an IPv6 host in brackets", "[core][config]") {
    for (const char* bind :
         {"garbage", "9090", ":9090", "127.0.0.1:", "127.0.0.1:0", "127.0.0.1:99999", "127.0.0.1:80x", "127.0.0.1:-1",
          "a b:9090", "::1:9090", "[::1]:9090x", "[::1]9090", "[]:9090", "[::1:9090"}) {
        INFO(bind);
        auto cfg = parse_config(bind_json(bind));
        REQUIRE_FALSE(cfg);
        REQUIRE(cfg.error().code == ErrorCode::config_invalid);
        REQUIRE(cfg.error().message.starts_with("metrics_bind must be host:port"));
    }
    for (const char* bind : {"127.0.0.1:9090", "0.0.0.0:9090", "localhost:65535", "[::1]:9090", "127.0.0.1:1"}) {
        INFO(bind);
        auto cfg = parse_config(bind_json(bind));
        REQUIRE(cfg);
        REQUIRE(cfg->metrics_bind == bind);
        REQUIRE(cfg->metrics_bind.view() == bind);
    }
}

/* nlohmann decodes an integer through get_arithmetic_value: a float is static_casted (1.9 -> 1) and an integer that
   does not fit is wrapped (4294967297 -> 1), so a typo'd id or quota would run as a plausible number. Checked while
   the document is still JSON, so the message names the key rather than the JSON type. */
TEST_CASE("config: an integral setting must be a whole number inside its type", "[core][config]") {
    const std::string hash = R"("api_hash":"abcdef0123456789abcdef0123456789")";
    const std::string creds = R"("api_id":1,)" + hash + R"(,"husband_user_id":1)";
    const std::vector<std::pair<std::string, std::string>> cases{
        {R"({"telegram":{"api_id":1.9,)" + hash + "}}", "telegram.api_id must be an integer"},
        {R"({"telegram":{"api_id":1e100,)" + hash + "}}", "telegram.api_id must be an integer"},
        {R"({"telegram":{"api_id":4294967297,)" + hash + "}}", "telegram.api_id must be between"},
        {R"({"telegram":{"api_id":1,)" + hash + R"(,"auth_max_attempts":2.5}})",
         "telegram.auth_max_attempts must be an integer"},
        {R"({"telegram":{"api_id":1,)" + hash + R"(,"husband_user_id":9223372036854775808}})",
         "telegram.husband_user_id must be between"},
        {R"({"logging":{"max_size_mb":1e100},"telegram":{)" + creds + "}}", "logging.max_size_mb must be an integer"},
        {R"({"llm":{"tools":{"max_rounds":0}},"telegram":{)" + creds + "}}", "llm.tools.max_rounds must be between"},
        {R"({"llm":{"tools":{"max_rounds":17}},"telegram":{)" + creds + "}}", "llm.tools.max_rounds must be between"},
    };
    for (const auto& [json, expected] : cases) {
        INFO(json);
        auto cfg = parse_config(json);
        REQUIRE_FALSE(cfg);
        REQUIRE(cfg.error().code == ErrorCode::config_invalid);
        REQUIRE(cfg.error().message.starts_with(expected));
    }

    /* The ceiling is inclusive: the largest int32 passes, one past it does not, and the int64 id has the wider one. */
    REQUIRE(parse_config(R"({"telegram":{"api_id":2147483647,)" + hash + R"(,"husband_user_id":1}})"));
    REQUIRE_FALSE(parse_config(R"({"telegram":{"api_id":2147483648,)" + hash + R"(,"husband_user_id":1}})"));
    REQUIRE(parse_config(R"({"telegram":{"api_id":1,)" + hash + R"(,"husband_user_id":9223372036854775807}})"));
    /* The tool loop's own range, both edges inclusive: one round is a plain reply, sixteen is already a broken model. */
    REQUIRE(parse_config(R"({"llm":{"tools":{"max_rounds":1}},"telegram":{"api_id":1,)" + hash +
                         R"(,"husband_user_id":1}})"));
    REQUIRE(parse_config(R"({"llm":{"tools":{"max_rounds":16}},"telegram":{"api_id":1,)" + hash +
                         R"(,"husband_user_id":1}})"));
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

} // namespace aw::smlq_sfw::core
