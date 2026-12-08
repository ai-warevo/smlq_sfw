/** @file cli.hpp --version / --help text, detected before logger and config */

#ifndef APP_CLI_HPP
#define APP_CLI_HPP

#include <optional>
#include <span>
#include <string>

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

} // namespace aw::smlq_sfw::app

#endif // APP_CLI_HPP
