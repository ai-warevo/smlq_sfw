/** @file cli.cpp version_text / help_text / cli_text (fmt::print output, exit 0), the shared flag scan and
    --import-history's value with its usage check */

#include "app/cli.hpp"

#include "smlq_sfw/build_info.hpp"

#include <fmt/core.h>

#include <algorithm>
#include <filesystem>
#include <fstream>
#include <string>
#include <string_view>

namespace aw::smlq_sfw::app {

namespace {

/* Whether `path` is a file this process can open. A directory, a missing file and a file the process may not read
   would all fail the import the same way, and the command is refused before anything is built, so one sentence
   covers them. */
bool readable_export(const std::string& path) {
    std::error_code ignored;
    if (!std::filesystem::is_regular_file(path, ignored)) return false;
    return std::ifstream{path, std::ios::binary}.is_open();
}

} // namespace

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
           "  --import-history <path>\n"
           "                    import a Telegram JSON export before the channel starts, then run\n"
           "  --import-history=<path>\n"
           "                    same as --import-history <path>\n"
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

std::optional<std::string> flag_value(std::span<char*> argv, std::string_view flag) {
    const auto args = argv.subspan(std::min<std::size_t>(argv.size(), 1));
    for (auto it = args.begin(); it != args.end(); ++it) {
        const std::string_view arg = *it;
        if (arg == flag) return (it + 1 != args.end()) ? std::string(*(it + 1)) : std::string();
        if (arg.size() > flag.size() && arg.starts_with(flag)) {
            const std::string_view rest = arg.substr(flag.size());
            if (rest.starts_with('=')) return std::string(rest.substr(1));
        }
    }
    return std::nullopt;
}

std::expected<std::optional<std::string>, core::Error> import_history_flag(std::span<char*> argv) {
    auto path = flag_value(argv, "--import-history");
    if (!path) return std::nullopt;
    if (path->empty()) {
        return std::unexpected(core::Error(core::ErrorCode::config_read_fail, "--import-history requires a path"));
    }
    if (!readable_export(*path)) {
        return std::unexpected(
            core::Error(core::ErrorCode::config_read_fail, fmt::format("cannot read the export '{}'", *path)));
    }
    return path;
}

} // namespace aw::smlq_sfw::app
