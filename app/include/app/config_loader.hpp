/** @file config_loader.hpp load_config(argv): --config > SMLQ_CONFIG_PATH > ./config.json, then `extends` and validate */

#ifndef APP_CONFIG_LOADER_HPP
#define APP_CONFIG_LOADER_HPP

#include "core/config.hpp"

#include <expected>
#include <span>

namespace aw::smlq_sfw::app {

/**
 * Loads the selected config file (`--config <path>` > SMLQ_CONFIG_PATH > ./config.json), resolving its one-level
 * `extends` before validation. The path is the only bootstrap
 * input outside the file; every other setting, secrets included, comes from the JSON.
 * A missing default path yields defaults, which are then validated and rejected for lacking credentials;
 * a missing explicit path is an error.
 */
std::expected<core::Config, core::Error> load_config(std::span<char*> argv);

/**
 * Wipes the Telegram secrets a loaded config holds — `api_hash`, `phone`, `proxy` and `tdlib_db_key` — and
 * nothing else, so a caller that re-reads the non-secret settings finds them intact. The owner of a `core::Config`
 * calls this when it no longer needs the secret values: `app::run` from a scope guard around the run. `noexcept`
 * because it runs on the exception path too.
 */
void wipe_config_secrets(core::Config& config) noexcept;

} // namespace aw::smlq_sfw::app

#endif // APP_CONFIG_LOADER_HPP
