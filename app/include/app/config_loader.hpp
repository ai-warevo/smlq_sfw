/** @file config_loader.hpp load_config(argv): --config > SMLQ_CONFIG_PATH > ./config.json, then validate */

#ifndef APP_CONFIG_LOADER_HPP
#define APP_CONFIG_LOADER_HPP

#include "core/config.hpp"

#include <expected>
#include <span>

namespace aw::smlq_sfw::app {

/**
 * Loads config.json (`--config <path>` > SMLQ_CONFIG_PATH > ./config.json). The path is the only bootstrap
 * input outside the file; every other setting, secrets included, comes from the JSON.
 * A missing default path yields defaults, which are then validated and rejected for lacking credentials;
 * a missing explicit path is an error.
 */
std::expected<core::Config, core::Error> load_config(std::span<char*> argv);

} // namespace aw::smlq_sfw::app

#endif // APP_CONFIG_LOADER_HPP
