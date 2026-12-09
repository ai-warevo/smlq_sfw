/** @file config.cpp The root of the config: the root-key table, the two root scalars, the document's parse/validate
    order and the file loader. The sections themselves are parsed and validated next to their structs. */

#include "core/config.hpp"

#include "config/json_support.hpp"
#include "config/sections.hpp"

#include <fmt/core.h>
#include <nlohmann/json.hpp>

#include <fstream>
#include <iterator>
#include <new>
#include <stdexcept>
#include <string>
#include <string_view>
#include <utility>

namespace aw::smlq_sfw::core {

namespace {

constexpr auto kRootKeys = std::to_array<std::string_view>(
    {"telegram", "llm", "http_mock", "logging", "storage", "telemetry_enabled", "metrics_bind"});

Error invalid(std::string message) {
    return {ErrorCode::config_invalid, std::move(message)};
}

/* The two root scalars, beside the sections: `telemetry_enabled` is a boolean and `metrics_bind` is the checked
   address type, which has no empty value and is therefore built from its string here. */
std::expected<bool, Error> parse_telemetry_enabled(const nlohmann::json& doc) {
    const auto entry = doc.find("telemetry_enabled");
    if (entry == doc.end()) return true;
    auto value = config_detail::decode<bool>(*entry);
    if (!value) return std::unexpected(invalid(std::move(value.error())));
    return *value;
}

std::expected<MetricsBind, Error> parse_metrics_bind(const nlohmann::json& doc) {
    const auto entry = doc.find("metrics_bind");
    if (entry == doc.end()) return MetricsBind::parse("127.0.0.1:9090").value();
    if (!entry->is_string())
        return std::unexpected(invalid("wrong field type: metrics_bind must be a host:port string"));
    auto parsed = MetricsBind::parse(entry->get<std::string>());
    if (!parsed) return std::unexpected(invalid(fmt::format("metrics_bind {}", parsed.error())));
    return std::move(*parsed);
}

} // namespace

std::string validate_config(const Config& cfg) {
    if (auto msg = config_detail::validate_telegram(cfg.telegram); !msg.empty()) return msg;
    if (auto msg = config_detail::validate_llm(cfg.llm); !msg.empty()) return msg;
    if (auto msg = config_detail::validate_storage(cfg.storage); !msg.empty()) return msg;
    return config_detail::validate_logging(cfg.logging);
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
    /* nlohmann's from_json skips what it is not told to read, so a typo or a setting this build no longer has would
       otherwise take a default in silence; the message names the key by its dot path and never its value. */
    if (auto unknown = config_detail::first_unknown_key(doc, "", kRootKeys); !unknown.empty()) {
        return std::unexpected(Error(ErrorCode::config_invalid, fmt::format("unknown key '{}'", unknown)));
    }

    Config cfg;
    auto telegram = config_detail::parse_telegram(doc);
    if (!telegram) return std::unexpected(invalid(std::move(telegram.error())));
    auto llm = config_detail::parse_llm(doc);
    if (!llm) return std::unexpected(invalid(std::move(llm.error())));
    auto http_mock = config_detail::parse_http_mock(doc);
    if (!http_mock) return std::unexpected(invalid(std::move(http_mock.error())));
    auto storage = config_detail::parse_storage(doc);
    if (!storage) return std::unexpected(invalid(std::move(storage.error())));
    auto logging = config_detail::parse_logging(doc);
    if (!logging) return std::unexpected(invalid(std::move(logging.error())));
    auto telemetry_enabled = parse_telemetry_enabled(doc);
    if (!telemetry_enabled) return std::unexpected(std::move(telemetry_enabled.error()));
    auto metrics_bind = parse_metrics_bind(doc);
    if (!metrics_bind) return std::unexpected(std::move(metrics_bind.error()));

    cfg.telegram = std::move(*telegram);
    cfg.llm = std::move(*llm);
    cfg.http_mock = std::move(*http_mock);
    cfg.storage = std::move(*storage);
    cfg.logging = std::move(*logging);
    cfg.telemetry_enabled = *telemetry_enabled;
    cfg.metrics_bind = std::move(*metrics_bind);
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
    const auto name = path.string();
    /* The file is read whole and parsed whole, so its size is the first bound: a file past the ceiling is a wrong
       path — a log, a database — and reading it first would fill the heap to find that out. */
    std::error_code size_error;
    const auto size = std::filesystem::file_size(path, size_error);
    if (!size_error && size > kMaxConfigFileBytes) {
        return std::unexpected(
            Error(ErrorCode::config_read_fail, fmt::format("config file '{}' is {} bytes, over the {}-byte ceiling",
                                                           name, size, kMaxConfigFileBytes)));
    }
    try {
        const std::string text{std::istreambuf_iterator<char>(in), std::istreambuf_iterator<char>()};
        auto cfg = parse_config(text);
        if (!cfg) cfg.error().message = fmt::format("{}: {}", name, cfg.error().message);
        return cfg;
    } catch (const std::bad_alloc&) {
        return std::unexpected(
            Error(ErrorCode::config_read_fail, fmt::format("config file '{}' is too large to load", name)));
    } catch (const std::length_error&) {
        return std::unexpected(
            Error(ErrorCode::config_read_fail, fmt::format("config file '{}' is too large to load", name)));
    }
}

} // namespace aw::smlq_sfw::core
