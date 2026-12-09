/** @file cli_test.cpp --version / --help exit 0 with the baked build metadata */

#include "app/app.hpp"
#include "app/cli.hpp"

#include "smlq_sfw/build_info.hpp"

#include "test_env.hpp"

#include <catch2/catch_test_macros.hpp>

#include <ctre.hpp>
#include <fmt/core.h>

#include <filesystem>
#include <fstream>
#include <optional>
#include <string>
#include <string_view>
#include <vector>

/*
 * The flags must answer before the logger and the config exist, so every case here drives the production
 * entry point `app::run` in a working directory that holds no config file: a path that touched either would
 * fail closed with exit code 1 instead of 0.
 */

namespace {

namespace app = aw::smlq_sfw::app;
namespace build = aw::smlq_sfw::build;

struct ScratchCwd {
    std::filesystem::path old = std::filesystem::current_path();
    std::filesystem::path dir = std::filesystem::temp_directory_path() / "smlq_cli_test";
    ScratchCwd() {
        std::filesystem::remove_all(dir);
        std::filesystem::create_directories(dir);
        std::filesystem::current_path(dir);
    }
    ~ScratchCwd() {
        std::filesystem::current_path(old);
        std::filesystem::remove_all(dir);
    }
    ScratchCwd(const ScratchCwd&) = delete;
    ScratchCwd& operator=(const ScratchCwd&) = delete;
};

std::string run_app(const std::vector<std::string>& args) {
    std::vector<std::string> storage{"smlq_sfw"};
    storage.insert(storage.end(), args.begin(), args.end());
    std::vector<char*> argv;
    argv.reserve(storage.size());
    for (auto& a : storage)
        argv.push_back(a.data());
    smlq_test::CaptureStdout capture;
    const int code = app::run(std::span<char*>{argv});
    REQUIRE(code == 0);
    return capture.str();
}

/* import_history_flag over a synthetic argv: the program name first, as the shell passes it. */
std::expected<std::optional<std::string>, aw::smlq_sfw::core::Error> parse_import(std::vector<std::string> args) {
    args.insert(args.begin(), "smlq_sfw");
    std::vector<char*> argv;
    argv.reserve(args.size());
    for (auto& arg : args)
        argv.push_back(arg.data());
    return app::import_history_flag(std::span<char*>{argv});
}

} // namespace

TEST_CASE("cli: baked build metadata has the documented shape", "[app][cli]") {
    REQUIRE(ctre::match<R"(^\d+\.\d+\.\d+$)">(build::kVersion));
    /* A short SHA — `git rev-parse --short` gives 7 to 40 hex digits — with the dirty marker, or the one word
       a build without a git checkout (a source tarball) prints. */
    REQUIRE(ctre::match<R"(^([0-9a-f]{7,40}(-dirty)?|unknown)$)">(build::kGitRevision));
    const std::string_view build_type = build::kBuildType;
    REQUIRE((build_type == "Debug" || build_type == "Release" || build_type == "Unspecified"));
    REQUIRE_FALSE(build::kCompilerId.empty());
    REQUIRE_FALSE(build::kCompilerVersion.empty());
    REQUIRE_FALSE(build::kSystemName.empty());
    REQUIRE_FALSE(build::kSystemProcessor.empty());
}

TEST_CASE("cli: --version and -v print the build metadata and exit 0", "[app][cli]") {
    ScratchCwd cwd;
    const std::string expected = fmt::format(
        "smlq_sfw {}\nrevision={}\nbuild_type={}\ncompiler={} {}\nsystem={} {}\n", build::kVersion, build::kGitRevision,
        build::kBuildType, build::kCompilerId, build::kCompilerVersion, build::kSystemName, build::kSystemProcessor);
    CHECK(run_app({"--version"}) == expected);
    CHECK(run_app({"-v"}) == expected);
}

TEST_CASE("cli: --help and -h print the usage and exit 0", "[app][cli]") {
    ScratchCwd cwd;
    for (const auto* flag : {"--help", "-h"}) {
        const auto out = run_app({flag});
        CHECK(out.starts_with("Usage: smlq_sfw [OPTIONS]\n"));
        CHECK(out.contains("--config <path>"));
        CHECK(out.contains("--config=<path>"));
        CHECK(out.contains("SMLQ_CONFIG_PATH"));
        CHECK(out.contains("-v, --version"));
        CHECK(out.contains("-h, --help"));
    }
}

TEST_CASE("cli: flags are honoured anywhere in argv", "[app][cli]") {
    ScratchCwd cwd;
    CHECK(run_app({"--config", "nonexistent.json", "--version"}) == app::version_text() + "\n");
    CHECK(run_app({"--config=nonexistent.json", "-h"}) == app::help_text() + "\n");
}

TEST_CASE("cli: --version exits 0 where the logger could not initialise", "[app][cli]") {
    ScratchCwd cwd;
    /* The file sink cannot open this (app_test.cpp: a Warn on the console, never an exit): returning before the
       logger is the proof. */
    std::filesystem::create_directory(cwd.dir / "smlq_sfw.log");
    REQUIRE(run_app({"--version"}) == app::version_text() + "\n");
    REQUIRE(std::filesystem::is_directory(cwd.dir / "smlq_sfw.log"));
}

TEST_CASE("cli: cli_text leaves an unflagged run alone", "[app][cli]") {
    std::vector<std::string> storage{"smlq_sfw", "--config", "x.json"};
    std::vector<char*> argv{storage.at(0).data(), storage.at(1).data(), storage.at(2).data()};
    REQUIRE_FALSE(app::cli_text(std::span<char*>{argv}).has_value());
}

/* --import-history names the export the run imports before the channel starts, in both forms and anywhere in argv. */
TEST_CASE("cli: --import-history names the export to import", "[app][cli]") {
    ScratchCwd cwd;
    const auto export_path = cwd.dir / "export.json";
    std::ofstream{export_path} << "{}";
    const std::string file = export_path.string();
    for (const auto& args :
         {std::vector<std::string>{"--import-history", file}, std::vector<std::string>{"--import-history=" + file},
          std::vector<std::string>{"--config", "x.json", "--import-history", file}}) {
        const auto parsed = parse_import(args);
        REQUIRE(parsed.has_value());
        REQUIRE(*parsed == std::optional<std::string>{file});
    }
    /* A run without the flag asks for no import, and another flag's value is not the import's. */
    const auto absent = parse_import({"--config", file});
    REQUIRE(absent.has_value());
    REQUIRE_FALSE(absent->has_value());
}

/* No path, an empty one, a missing file and a directory are the usage error --config uses: config_read_fail, answered
   before anything is built, so a typo costs neither TDLib nor the channel. */
TEST_CASE("cli: --import-history refuses a path it cannot read", "[app][cli]") {
    ScratchCwd cwd;
    const auto no_value = parse_import({"--import-history"});
    REQUIRE_FALSE(no_value.has_value());
    REQUIRE(no_value.error().code == aw::smlq_sfw::core::ErrorCode::config_read_fail);
    REQUIRE(no_value.error().message == "--import-history requires a path");

    const auto empty = parse_import({"--import-history="});
    REQUIRE_FALSE(empty.has_value());
    REQUIRE(empty.error().message == "--import-history requires a path");

    for (const auto& path : {(cwd.dir / "missing.json").string(), cwd.dir.string()}) {
        const auto refused = parse_import({"--import-history", path});
        REQUIRE_FALSE(refused.has_value());
        REQUIRE(refused.error().code == aw::smlq_sfw::core::ErrorCode::config_read_fail);
        CHECK(refused.error().message.contains(path));
    }
}
