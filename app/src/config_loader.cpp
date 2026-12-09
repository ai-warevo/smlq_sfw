/** @file config_loader.cpp path policy + the one env read (SMLQ_CONFIG_PATH via platform::get_env) +
    core::validate_config */

#include "app/config_loader.hpp"

#include "platform/env.hpp"
#include "platform/secret_string.hpp"
#include "telemetry/logger.hpp"

#include <algorithm>
#include <cstddef>
#include <filesystem>
#include <optional>
#include <string>
#include <string_view>

namespace plat = aw::smlq_sfw::platform;
namespace tel = aw::smlq_sfw::telemetry;

namespace aw::smlq_sfw::app {

namespace {

constexpr std::string_view kDefaultPath = "config.json";

/* The one environment variable the process reads: where the config file lives. A setting it is not — every setting,
   secrets included, comes from the file. */
std::string config_path_env() {
    return plat::get_env("SMLQ_CONFIG_PATH").value_or(std::string{});
}

/* Returns the --config value if present; a trailing `--config` without value yields an empty string. The flag scan
   starts after argv[0], and an empty argv (a host that passes no arguments at all) has no argv[0] to start after. */
std::optional<std::string> config_flag(std::span<char*> argv) {
    const auto args = argv.subspan(std::min<std::size_t>(argv.size(), 1));
    for (auto it = args.begin(); it != args.end(); ++it) {
        const std::string_view arg = *it;
        if (arg == "--config") return (it + 1 != args.end()) ? std::string(*(it + 1)) : std::string();
        if (arg.starts_with("--config=")) return std::string(arg.substr(std::string_view("--config=").size()));
    }
    return std::nullopt;
}

} // namespace

std::expected<core::Config, core::Error> load_config(std::span<char*> argv) {
    std::string path;
    bool explicit_path = true;
    if (auto flag = config_flag(argv)) {
        path = *flag;
    } else if (path = config_path_env(); path.empty()) {
        path = kDefaultPath;
        explicit_path = false;
    }
    if (path.empty()) {
        return std::unexpected(core::Error(core::ErrorCode::config_read_fail, "--config requires a path"));
    }

    core::Config cfg;
    if (!explicit_path && !std::filesystem::exists(path)) {
        tel::Warn("config: '{}' not found, using built-in defaults", path);
    } else if (auto loaded = core::load_config_file(path)) {
        tel::Info("config: loaded '{}'", path);
        cfg = std::move(*loaded);
    } else {
        return std::unexpected(std::move(loaded.error()));
    }

    /* Built-in defaults carry no credentials: the missing-file path must fail closed exactly like a bad file. */
    if (auto msg = core::validate_config(cfg); !msg.empty()) {
        return std::unexpected(core::Error(core::ErrorCode::config_invalid, msg));
    }
    return cfg;
}

void wipe_config_secrets(core::Config& config) noexcept {
    plat::wipe_string(config.telegram.api_hash);
    plat::wipe_string(config.telegram.phone);
    plat::wipe_string(config.telegram.proxy);
    plat::wipe_string(config.telegram.tdlib_db_key);
}

} // namespace aw::smlq_sfw::app
