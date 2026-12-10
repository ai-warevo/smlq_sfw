/** @file cli.hpp --version / --help text, detected before logger and config; --import-history's and
    --approve-personality's paths and their checks */

#ifndef APP_CLI_HPP
#define APP_CLI_HPP

#include "core/error.hpp"

#include <expected>
#include <optional>
#include <span>
#include <string>
#include <string_view>

namespace aw::smlq_sfw::app {

/* The text `smlq_sfw --version` prints: version and git revision first, then the configure-time toolchain
   (smlq_sfw/build_info.hpp). */
[[nodiscard]] std::string version_text();

/* The text `smlq_sfw --help` prints. */
[[nodiscard]] std::string help_text();

/* Returns the text to print when argv asks for `--version` / `-v` or `--help` / `-h` (the first one found,
   wherever it appears), nullopt when the run should continue. Checked before the logger and the config, so
   neither credentials nor a writable working directory are needed to answer. */
[[nodiscard]] std::optional<std::string> cli_text(std::span<char*> argv);

/* The value of `--flag <value>` / `--flag=<value>`, the first occurrence after argv[0]: nullopt when argv does not
   name the flag, an empty string when it names it without a value. The scan every run-target flag shares, so
   `--config` and `--import-history` are read one way. */
[[nodiscard]] std::optional<std::string> flag_value(std::span<char*> argv, std::string_view flag);

/* `--import-history <path>` / `--import-history=<path>`: the export the run imports before the channel starts.
   No value when the flag is absent (nullopt inside) and a usage error — the same `config_read_fail` as `--config`
   without a path — when it carries none or names something that is not a readable file. Read before the config is
   trusted, so a typo costs neither TDLib nor the channel. */
[[nodiscard]] std::expected<std::optional<std::string>, core::Error> import_history_flag(std::span<char*> argv);

/* `--approve-personality <path>` / `--approve-personality=<path>`: the JSON profile one run approves, then exits.
   No value when the flag is absent (nullopt inside) and a usage error — the same `config_read_fail` — when it
   carries none, names something that is not a readable file, or is combined with `--import-history`: one command
   per run. Read before the config is trusted, so a typo costs neither TDLib nor the channel. */
[[nodiscard]] std::expected<std::optional<std::string>, core::Error> approve_personality_flag(std::span<char*> argv);

} // namespace aw::smlq_sfw::app

#endif // APP_CLI_HPP
