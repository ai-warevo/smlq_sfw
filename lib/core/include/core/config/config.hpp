/** @file config.hpp Config — the sections together — and the parse/validate/load entry points */

#ifndef CORE_CONFIG_CONFIG_HPP
#define CORE_CONFIG_CONFIG_HPP

#include "core/config/brain.hpp"
#include "core/config/facts.hpp"
#include "core/config/llm.hpp"
#include "core/config/logging.hpp"
#include "core/config/proactive.hpp"
#include "core/config/quiet_hours.hpp"
#include "core/config/storage.hpp"
#include "core/config/telegram.hpp"
#include "core/error.hpp"

#include <cstdint>
#include <expected>
#include <filesystem>
#include <string_view>

namespace aw::smlq_sfw::core {

/* Only what the current phase reads. A setting for a later feature is added here, with its validation and its
   line in README and config.base.json, by the change that implements the feature — never ahead of it. */
struct Config {
    TelegramConfig telegram;
    LlmConfig llm;
    HttpMockConfig http_mock;
    LoggingConfig logging;
    StorageConfig storage;
    FactsConfig facts;
    BrainConfig brain;
    /* The shared night and the bounds of writing first: the proactive policy is their one reader now, the presence
       gate joins it with its phase. */
    QuietHoursConfig quiet_hours;
    ProactiveConfig proactive;
    bool telemetry_enabled = true;
    MetricsBind metrics_bind = MetricsBind::parse("127.0.0.1:9090").value();
};

/* The ceiling on the config file itself: it is read whole and parsed whole, so its size is the first bound. A file
   past it is a wrong path (a log, a database) rather than a typo. docs/CONFIGURATION.md § Validation states it. */
inline constexpr std::uintmax_t kMaxConfigFileBytes = 1U << 20U;

/**
 * Parses the config JSON (all settings, including Telegram credentials). Omitted keys keep the struct defaults.
 * Errors: config_parse_fail (bad syntax), config_invalid (wrong type, out-of-range value).
 */
std::expected<Config, Error> parse_config(std::string_view json_text);

/** Returns the message of the first violated rule, or an empty string. parse_config() and load_config_file() apply it. */
std::string validate_config(const Config& cfg);

/** Reads and parses a config file; config_read_fail when it cannot be read or exceeds kMaxConfigFileBytes. */
std::expected<Config, Error> load_config_file(const std::filesystem::path& path);

} // namespace aw::smlq_sfw::core

#endif // CORE_CONFIG_CONFIG_HPP
