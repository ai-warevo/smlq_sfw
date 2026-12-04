#include "core/config.hpp"

#include <ctre.hpp>
#include <fmt/core.h>
#include <nlohmann/json.hpp>

#include <algorithm>
#include <array>
#include <charconv>
#include <cmath>
#include <fstream>
#include <iterator>
#include <string>

namespace aw::smlq_sfw::core {

/* Macros must live in the type's namespace. */
/* A rate object must be complete: a lone key would silently take RateLimit{}'s default instead of the
   tier's default (e.g. contact_rate's 1/3), so the pair is all-or-nothing. */
NLOHMANN_DEFINE_TYPE_NON_INTRUSIVE(RateLimit, burst, refill_per_sec)
NLOHMANN_DEFINE_TYPE_NON_INTRUSIVE_WITH_DEFAULT(TelegramConfig, name, enabled, api_id, api_hash, phone, tdlib_db_path,
                                                husband_user_id, allowed_chats, auth_max_attempts, connect_timeout_sec,
                                                connect_attempts, contact_rate, husband_rate, outbound_rate)
NLOHMANN_DEFINE_TYPE_NON_INTRUSIVE_WITH_DEFAULT(LLMConfig, endpoint, timeout_ms, model)
NLOHMANN_DEFINE_TYPE_NON_INTRUSIVE_WITH_DEFAULT(TTSConfig, endpoint, timeout_ms, voice)
NLOHMANN_DEFINE_TYPE_NON_INTRUSIVE_WITH_DEFAULT(ImageConfig, endpoint, timeout_ms)
NLOHMANN_DEFINE_TYPE_NON_INTRUSIVE_WITH_DEFAULT(StorageConfig, path, enable_wal)
NLOHMANN_DEFINE_TYPE_NON_INTRUSIVE_WITH_DEFAULT(Config, telegram, llm, tts, image, storage, log_level,
                                                telemetry_enabled, metrics_bind)

namespace {

constexpr std::array<std::string_view, 6> kLogLevels{"TRACE", "DEBUG", "INFO", "WARN", "ERROR", "CRITICAL"};

/* Zero refill would lock a bucket forever, so it is rejected along with burst <= 0. */
std::string check_rate(const char* name, const RateLimit& limit) {
    if (!std::isfinite(limit.burst) || limit.burst <= 0.0) return fmt::format("telegram.{}.burst must be > 0", name);
    if (!std::isfinite(limit.refill_per_sec) || limit.refill_per_sec <= 0.0) {
        return fmt::format("telegram.{}.refill_per_sec must be > 0", name);
    }
    return {};
}

} // namespace

std::string validate_config(const Config& cfg) {
    const auto& tg = cfg.telegram;
    /* Credentials first: config.json.example's placeholders must be named before any derived check fires. */
    if (tg.api_id <= 0) return "telegram.api_id must be > 0";
    if (!ctre::match<R"([0-9a-fA-F]{32})">(tg.api_hash)) return "telegram.api_hash must be 32 hexadecimal characters";
    if (tg.husband_user_id <= 0) return "telegram.husband_user_id must be > 0";
    if (tg.tdlib_db_path.empty()) return "telegram.tdlib_db_path must be non-empty";
    if (tg.auth_max_attempts <= 0) return "telegram.auth_max_attempts must be > 0";
    if (tg.connect_timeout_sec <= 0) return "telegram.connect_timeout_sec must be > 0";
    if (tg.connect_attempts <= 0) return "telegram.connect_attempts must be > 0";
    for (const auto& [name, limit] :
         {std::pair{"contact_rate", tg.contact_rate}, std::pair{"husband_rate", tg.husband_rate},
          std::pair{"outbound_rate", tg.outbound_rate}}) {
        if (auto msg = check_rate(name, limit); !msg.empty()) return msg;
    }
    if (std::ranges::find(kLogLevels, cfg.log_level) == kLogLevels.end()) {
        return fmt::format("log_level must be one of TRACE, DEBUG, INFO, WARN, ERROR, CRITICAL, got '{}'",
                           cfg.log_level);
    }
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
    if (cfg.llm.timeout_ms <= 0) return "llm.timeout_ms must be > 0";
    if (cfg.tts.timeout_ms <= 0) return "tts.timeout_ms must be > 0";
    if (cfg.image.timeout_ms <= 0) return "image.timeout_ms must be > 0";
    return {};
}

std::expected<Config, Error> parse_config(std::string_view json_text) {
    using nlohmann::json;
    const json doc = json::parse(json_text, nullptr, /*allow_exceptions=*/false);
    if (doc.is_discarded()) {
        return std::unexpected(Error(ErrorCode::config_parse_fail, "config is not valid JSON"));
    }
    if (!doc.is_object()) {
        return std::unexpected(Error(ErrorCode::config_invalid, "config root must be a JSON object"));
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

} // namespace aw::smlq_sfw::core
