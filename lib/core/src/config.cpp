/** @file config.cpp The bodies behind core/config.hpp: the nlohmann_json field maps and defaults of every section,
    parse_config(), the proxy share-link and tdlib_db_key decoders, and the rule text validate_config() reports —
    the header declares the contract, this file decides what a file, a link and a key mean. */

#include "core/config.hpp"

#include <ctre.hpp>
#include <fmt/core.h>
#include <nlohmann/json.hpp>

#include <algorithm>
#include <array>
#include <cctype>
#include <charconv>
#include <cmath>
#include <fstream>
#include <iterator>
#include <span>
#include <string>

namespace aw::smlq_sfw::core {

/* Macros must live in the type's namespace. */
/* A rate object must be complete: a lone key would silently take RateLimit{}'s default instead of the
   tier's default (e.g. contact_rate's 1/3), so the pair is all-or-nothing. */
NLOHMANN_DEFINE_TYPE_NON_INTRUSIVE(RateLimit, burst, refill_per_sec)
NLOHMANN_DEFINE_TYPE_NON_INTRUSIVE_WITH_DEFAULT(TelegramConfig, api_id, api_hash, phone, tdlib_db_path, husband_user_id,
                                                auth_max_attempts, connect_timeout_sec, connect_attempts,
                                                receive_failure_limit, proxy, tdlib_db_key, contact_rate, husband_rate,
                                                message_rate, outbound_rate)
NLOHMANN_DEFINE_TYPE_NON_INTRUSIVE_WITH_DEFAULT(LlmConfig, endpoint, model, system_prompt, use_mock)
NLOHMANN_DEFINE_TYPE_NON_INTRUSIVE_WITH_DEFAULT(HttpMockConfig, endpoint)
NLOHMANN_DEFINE_TYPE_NON_INTRUSIVE_WITH_DEFAULT(LoggingConfig, level, file, max_size_mb, max_files)
NLOHMANN_DEFINE_TYPE_NON_INTRUSIVE_WITH_DEFAULT(Config, telegram, llm, http_mock, logging, telemetry_enabled,
                                                metrics_bind)

/* The keys of each object, in the order of the macro directly above: parse_config() rejects any other key by name
   instead of ignoring it. nlohmann's from_json skips what it is not told to read, so a typo or a setting this build
   no longer has would otherwise take a default in silence. */
constexpr auto kRateLimitKeys = std::to_array<std::string_view>({"burst", "refill_per_sec"});
constexpr auto kTelegramKeys = std::to_array<std::string_view>(
    {"api_id", "api_hash", "phone", "tdlib_db_path", "husband_user_id", "auth_max_attempts", "connect_timeout_sec",
     "connect_attempts", "receive_failure_limit", "proxy", "tdlib_db_key", "contact_rate", "husband_rate",
     "message_rate", "outbound_rate"});
constexpr auto kLlmKeys = std::to_array<std::string_view>({"endpoint", "model", "system_prompt", "use_mock"});
constexpr auto kHttpMockKeys = std::to_array<std::string_view>({"endpoint"});
constexpr auto kLoggingKeys = std::to_array<std::string_view>({"level", "file", "max_size_mb", "max_files"});
constexpr auto kRootKeys =
    std::to_array<std::string_view>({"telegram", "llm", "http_mock", "logging", "telemetry_enabled", "metrics_bind"});

namespace {

/* The one table of level names, in LogLevel order: parse_log_level() and log_level_name() both read it. */
constexpr std::array<std::string_view, 6> kLogLevelNames{"TRACE", "DEBUG", "INFO", "WARN", "ERROR", "CRITICAL"};

/* `text` in any letter case against an upper-case name. */
bool iequals_upper(std::string_view text, std::string_view upper) {
    return text.size() == upper.size() && std::ranges::equal(text, upper, [](char x, char y) {
               return std::toupper(static_cast<unsigned char>(x)) == y;
           });
}

/* Zero refill would lock a bucket forever, so it is rejected along with burst <= 0. */
std::string check_rate(const char* name, const RateLimit& limit) {
    if (!std::isfinite(limit.burst) || limit.burst <= 0.0) return fmt::format("telegram.{}.burst must be > 0", name);
    if (!std::isfinite(limit.refill_per_sec) || limit.refill_per_sec <= 0.0) {
        return fmt::format("telegram.{}.refill_per_sec must be > 0", name);
    }
    return {};
}

/* An HTTP(S) base URL the client appends its paths to: a query, a fragment, whitespace or a trailing slash would all
   land inside the request line. */
std::string check_base_url(const char* name, const std::string& url) {
    if (url.empty() || !(url.starts_with("http://") || url.starts_with("https://")) ||
        url.find_first_of("?# ") != std::string::npos || url.ends_with('/')) {
        return fmt::format("{} must be an HTTP(S) base URL without query, fragment, whitespace, or trailing slash",
                           name);
    }
    return {};
}

constexpr std::string_view kProxyHelp =
    "telegram.proxy must be a tg://proxy?server=…&port=…&secret=… or "
    "tg://socks?server=…&port=… link (https://t.me/proxy?… and https://t.me/socks?… "
    "work too)";

/* Percent-decoding for query values, the encoding Telegram's link generator uses for user and pass. A malformed
   escape is kept as written: whether the value is acceptable is TDLib's call. */
std::string url_decode(std::string_view text) {
    std::string out;
    out.reserve(text.size());
    for (std::size_t i = 0; i < text.size(); ++i) {
        if (text.at(i) == '%' && i + 2 < text.size()) {
            int value = 0;
            const auto [end, ec] = std::from_chars(text.data() + i + 1, text.data() + i + 3, value, 16);
            if (ec == std::errc{} && end == text.data() + i + 3) {
                out.push_back(static_cast<char>(value));
                i += 2;
                continue;
            }
        }
        out.push_back(text.at(i));
    }
    return out;
}

/* Value of `key` in an `a=1&b=2` query, percent-decoded; empty when absent. */
std::string query_arg(std::string_view query, std::string_view key) {
    for (auto rest = query; !rest.empty();) {
        const auto separator = rest.find('&');
        const auto pair = rest.substr(0, separator);
        rest = separator == std::string_view::npos ? std::string_view{} : rest.substr(separator + 1);
        if (pair.starts_with(key) && pair.size() > key.size() && pair.at(key.size()) == '=') {
            return url_decode(pair.substr(key.size() + 1));
        }
    }
    return {};
}

/* The first key of `object` that is not in `keys`, as a dot path under `prefix`; empty when every key is known. The
   value is never part of the message: an unknown key may carry a secret. A section that is absent or not an object
   is left to the macros, which report its type. */
std::string first_unknown_key(const nlohmann::json& object, std::string_view prefix,
                              std::span<const std::string_view> keys) {
    for (auto entry = object.begin(); entry != object.end(); ++entry) {
        if (std::ranges::find(keys, entry.key()) == keys.end()) return fmt::format("{}{}", prefix, entry.key());
    }
    return {};
}

std::string first_unknown_key_in(const nlohmann::json& parent, const char* section, std::string_view prefix,
                                 std::span<const std::string_view> keys) {
    const auto entry = parent.find(section);
    if (entry == parent.end() || !entry->is_object()) return {};
    return first_unknown_key(*entry, prefix, keys);
}

/* Every object of the schema: the root, telegram, its four rate limits, llm, http_mock and logging. */
std::string first_unknown_key(const nlohmann::json& root) {
    auto unknown = first_unknown_key(root, "", kRootKeys);
    if (unknown.empty()) unknown = first_unknown_key_in(root, "telegram", "telegram.", kTelegramKeys);
    if (const auto telegram = root.find("telegram");
        unknown.empty() && telegram != root.end() && telegram->is_object()) {
        for (const char* rate : {"contact_rate", "husband_rate", "message_rate", "outbound_rate"}) {
            unknown = first_unknown_key_in(*telegram, rate, fmt::format("telegram.{}.", rate), kRateLimitKeys);
            if (!unknown.empty()) break;
        }
    }
    if (unknown.empty()) unknown = first_unknown_key_in(root, "llm", "llm.", kLlmKeys);
    if (unknown.empty()) unknown = first_unknown_key_in(root, "http_mock", "http_mock.", kHttpMockKeys);
    if (unknown.empty()) unknown = first_unknown_key_in(root, "logging", "logging.", kLoggingKeys);
    return unknown;
}

} // namespace

std::expected<ProxyConfig, std::string> parse_proxy_link(std::string_view link) {
    /* Telegram apps share the https://t.me/… form as readily as the tg:// one; the path and the query are the same. */
    if (link.starts_with("https://t.me/")) {
        link.remove_prefix(std::string_view{"https://t.me/"}.size());
    } else if (link.starts_with("tg://")) {
        link.remove_prefix(std::string_view{"tg://"}.size());
    } else {
        return std::unexpected(std::string{kProxyHelp});
    }
    const bool mtproto = link.starts_with("proxy?");
    if (!mtproto && !link.starts_with("socks?")) return std::unexpected(std::string{kProxyHelp});
    link.remove_prefix(std::string_view{"proxy?"}.size());

    ProxyConfig proxy;
    proxy.kind = mtproto ? ProxyConfig::Kind::mtproto : ProxyConfig::Kind::socks5;
    proxy.server = query_arg(link, "server");
    const auto port = query_arg(link, "port");
    if (proxy.server.empty() || port.empty())
        return std::unexpected(std::string{"telegram.proxy needs server= and port="});
    const auto [end, ec] = std::from_chars(port.data(), port.data() + port.size(), proxy.port);
    if (ec != std::errc{} || end != port.data() + port.size() || proxy.port < 1 || proxy.port > 65535) {
        return std::unexpected(std::string{"telegram.proxy port must be 1-65535"});
    }
    if (mtproto) {
        proxy.secret = query_arg(link, "secret");
        if (proxy.secret.empty())
            return std::unexpected(std::string{"telegram.proxy: a tg://proxy link needs secret="});
    } else {
        proxy.username = query_arg(link, "user");
        proxy.password = query_arg(link, "pass");
    }
    return proxy;
}

/* TDLib stretches a database key with two PBKDF2 rounds only, on the assumption that it is already random: a
   passphrase would be guessed from the file in hand. Hence hex — the shape `openssl rand -hex` prints — and a
   floor that rules out a few bytes of it. */
constexpr std::size_t kMinTdlibDbKeyBytes = 16;
constexpr std::string_view kDbKeyHelp =
    "telegram.tdlib_db_key must be hex-encoded (make one with `openssl rand -hex 32`)";

std::expected<std::string, std::string> parse_tdlib_db_key(std::string_view hex) {
    if (hex.size() % 2 != 0) return std::unexpected(std::string{kDbKeyHelp});
    std::string bytes(hex.size() / 2, '\0');
    for (std::size_t i = 0; i < bytes.size(); ++i) {
        /* Exactly two hex digits per byte: from_chars takes no sign and no prefix, and a short read is a bad digit. */
        const char* first = hex.data() + (2 * i);
        unsigned value = 0;
        const auto [end, ec] = std::from_chars(first, first + 2, value, 16);
        if (ec != std::errc{} || end != first + 2) return std::unexpected(std::string{kDbKeyHelp});
        bytes.at(i) = static_cast<char>(value);
    }
    if (bytes.size() < kMinTdlibDbKeyBytes) {
        return std::unexpected(fmt::format("telegram.tdlib_db_key must be at least {} bytes ({} hex characters): {}",
                                           kMinTdlibDbKeyBytes, 2 * kMinTdlibDbKeyBytes, kDbKeyHelp));
    }
    return bytes;
}

std::string validate_config(const Config& cfg) {
    const auto& tg = cfg.telegram;
    /* Credentials first: config.json.example's placeholders must be named before any derived check fires. */
    if (tg.api_id <= 0) return "telegram.api_id must be > 0";
    if (!ctre::match<R"([0-9a-fA-F]{32})">(tg.api_hash)) return "telegram.api_hash must be 32 hexadecimal characters";
    /* The number goes to Telegram as written, and Telegram answers a malformed one only at login time — after the
     * session directory, the proxy and the key were already handled. E.164: a country code never starts with 0, and
     * the number has at most 15 digits. The message names the rule, never the number. */
    if (!tg.phone.empty() && !ctre::match<R"(\+[1-9][0-9]{4,14})">(tg.phone)) {
        return "telegram.phone must be an international number — '+' followed by 5-15 digits — or empty to log in by "
               "QR";
    }
    if (tg.husband_user_id <= 0) return "telegram.husband_user_id must be > 0";
    if (tg.tdlib_db_path.empty()) return "telegram.tdlib_db_path must be non-empty";
    if (tg.auth_max_attempts <= 0) return "telegram.auth_max_attempts must be > 0";
    if (tg.connect_timeout_sec <= 0) return "telegram.connect_timeout_sec must be > 0";
    if (tg.connect_attempts <= 0) return "telegram.connect_attempts must be > 0";
    if (tg.receive_failure_limit <= 0) return "telegram.receive_failure_limit must be > 0";
    if (!tg.proxy.empty()) {
        if (auto proxy = parse_proxy_link(tg.proxy); !proxy) return proxy.error();
    }
    if (!tg.tdlib_db_key.empty()) {
        if (auto key = parse_tdlib_db_key(tg.tdlib_db_key); !key) return key.error();
    }
    for (const auto& [name, limit] :
         {std::pair{"contact_rate", tg.contact_rate}, std::pair{"husband_rate", tg.husband_rate},
          std::pair{"message_rate", tg.message_rate}, std::pair{"outbound_rate", tg.outbound_rate}}) {
        if (auto msg = check_rate(name, limit); !msg.empty()) return msg;
    }
    if (auto msg = check_base_url("llm.endpoint", cfg.llm.endpoint); !msg.empty()) return msg;
    if (auto msg = check_base_url("http_mock.endpoint", cfg.http_mock.endpoint); !msg.empty()) return msg;
    if (cfg.llm.model.empty()) return "llm.model must be non-empty";
    /* An empty prompt would make the model a bare completions endpoint with no character — the one reply the product
     * cannot give. Whitespace is not second-guessed: an operator who wants a minimal prompt may write one. */
    if (cfg.llm.system_prompt.empty()) return "llm.system_prompt must be non-empty";
    if (!parse_log_level(cfg.logging.level)) {
        return fmt::format("logging.level must be one of TRACE, DEBUG, INFO, WARN, ERROR, CRITICAL, got '{}'",
                           cfg.logging.level);
    }
    /* Rejected here by name rather than by the sink: a zero size makes spdlog refuse the file (dropped with a Warn),
       a zero count makes it truncate the file at every rotation. */
    if (cfg.logging.max_size_mb <= 0) return "logging.max_size_mb must be > 0";
    if (cfg.logging.max_files <= 0) return "logging.max_files must be > 0";
    if (cfg.telemetry_enabled) {
        const auto colon = cfg.metrics_bind.rfind(':');
        const auto port =
            colon == std::string::npos ? std::string_view{} : std::string_view(cfg.metrics_bind).substr(colon + 1);
        int value = 0;
        const auto [end, ec] = std::from_chars(port.data(), port.data() + port.size(), value);
        if (colon == 0 || ec != std::errc{} || end != port.data() + port.size() || value < 1 || value > 65535) {
            return fmt::format("metrics_bind must be host:port with port 1-65535, got '{}'", cfg.metrics_bind);
        }
    }
    return {};
}

std::expected<Config, Error> parse_config(std::string_view json_text) {
    /* core may not link platform, so the wipe primitive is out of reach here: the JSON text and the DOM's copies of
       the secrets are freed unwiped. */
    /* ponytail: the DOM and the file text keep unwiped secret copies — read the file in app or grant the edge */
    using nlohmann::json;
    const json doc = json::parse(json_text, nullptr, /*allow_exceptions=*/false);
    if (doc.is_discarded()) {
        return std::unexpected(Error(ErrorCode::config_parse_fail, "config is not valid JSON"));
    }
    if (!doc.is_object()) {
        return std::unexpected(Error(ErrorCode::config_invalid, "config root must be a JSON object"));
    }
    if (auto unknown = first_unknown_key(doc); !unknown.empty()) {
        return std::unexpected(Error(ErrorCode::config_invalid, fmt::format("unknown key '{}'", unknown)));
    }

    Config cfg;
    try {
        cfg = doc.get<Config>();
    } catch (const json::exception& e) {
        return std::unexpected(Error(ErrorCode::config_invalid, fmt::format("wrong field type: {}", e.what())));
    }
    if (auto msg = validate_config(cfg); !msg.empty()) {
        return std::unexpected(Error(ErrorCode::config_invalid, std::move(msg)));
    }
    return cfg;
}

std::expected<Config, Error> load_config_file(const std::filesystem::path& path) {
    std::ifstream in(path, std::ios::binary);
    if (!in) {
        return std::unexpected(
            Error(ErrorCode::config_read_fail, fmt::format("cannot read config file '{}'", path.string())));
    }
    const std::string text{std::istreambuf_iterator<char>(in), std::istreambuf_iterator<char>()};
    auto cfg = parse_config(text);
    if (!cfg) cfg.error().message = fmt::format("{}: {}", path.string(), cfg.error().message);
    return cfg;
}

std::optional<LogLevel> parse_log_level(std::string_view text) {
    for (std::size_t i = 0; i < kLogLevelNames.size(); ++i) {
        if (iequals_upper(text, kLogLevelNames.at(i))) return static_cast<LogLevel>(i);
    }
    return std::nullopt;
}

std::string_view log_level_name(LogLevel level) {
    return kLogLevelNames.at(static_cast<std::size_t>(level));
}

} // namespace aw::smlq_sfw::core
