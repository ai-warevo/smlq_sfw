/** @file cli.cpp version_text / help_text / cli_text (fmt::print output, exit 0) */

#include "app/cli.hpp"

#include "smlq_sfw/build_info.hpp"

#include <fmt/core.h>

#include <algorithm>
#include <string_view>

namespace aw::smlq_sfw::app {

/* Both texts carry no trailing newline: run() prints them with exactly one. */
std::string version_text() {
    return fmt::format("smlq_sfw {}\nrevision={}\nbuild_type={}\ncompiler={} {}\nsystem={} {}", build::kVersion,
                       build::kGitRevision, build::kBuildType, build::kCompilerId, build::kCompilerVersion,
                       build::kSystemName, build::kSystemProcessor);
}

std::string help_text() {
    return "Usage: smlq_sfw [OPTIONS]\n"
           "\n"
           "Options:\n"
           "  --config <path>   configuration file (default: $SMLQ_CONFIG_PATH, else ./config.json)\n"
           "  --config=<path>   same as --config <path>\n"
           "  -v, --version     print version and build information, then exit\n"
           "  -h, --help        print this help, then exit\n"
           "\n"
           "All settings, Telegram credentials included, live in the config file; the mode templates extend "
           "app/config.base.json.";
}

std::optional<std::string> cli_text(std::span<char*> argv) {
    /* argv[0] is the program name; subspan keeps an empty argv (argc == 0) well-defined. */
    for (const char* const arg : argv.subspan(std::min<std::size_t>(argv.size(), 1))) {
        const std::string_view view = arg;
        if (view == "--version" || view == "-v") return version_text();
        if (view == "--help" || view == "-h") return help_text();
    }
    return std::nullopt;
}

} // namespace aw::smlq_sfw::app
