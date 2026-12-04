#include "app/app.hpp"
#include "app/build_info.hpp"
#include "app/cli.hpp"

#include <catch2/catch_test_macros.hpp>

#include <ctre.hpp>
#include <fmt/core.h>

#include <cstdio>
#include <filesystem>
#include <fstream>
#include <memory>
#include <string>
#include <string_view>
#include <vector>

#include <unistd.h>

/*
 * The flags must answer before the logger and the config exist, so every case here drives the production
 * entry point `app::run` in a working directory that holds no config.json: a path that touched either would
 * fail closed with exit code 1 instead of 0.
 */

namespace {

namespace app = aw::smlq_sfw::app;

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

/* fmt::print writes to C stdout, not std::cout, so the capture swaps fd 1 for a file descriptor for the
   object's lifetime and puts the terminal back afterwards; Catch2's own output must keep reaching it. */
struct CaptureStdout {
    std::filesystem::path file = std::filesystem::temp_directory_path() / "smlq_cli_capture.txt";
    int saved = ::dup(STDOUT_FILENO);

    CaptureStdout() {
        REQUIRE(saved >= 0);
        /* A unique_ptr owns the FILE (unique_ptr's deleter is the only fclose), then fd 1 points at it. */
        const std::unique_ptr<std::FILE, int (*)(std::FILE*)> handle(std::fopen(file.string().c_str(), "w"),
                                                                     &std::fclose);
        REQUIRE(handle != nullptr);
        REQUIRE(::dup2(::fileno(handle.get()), STDOUT_FILENO) >= 0);
    }
    ~CaptureStdout() {
        std::fflush(stdout);
        ::dup2(saved, STDOUT_FILENO);
        ::close(saved);
        std::filesystem::remove(file);
    }
    CaptureStdout(const CaptureStdout&) = delete;
    CaptureStdout& operator=(const CaptureStdout&) = delete;

    [[nodiscard]] std::string str() const {
        std::fflush(stdout);
        std::ifstream in(file);
        return {std::istreambuf_iterator<char>(in), std::istreambuf_iterator<char>()};
    }
};

std::string run_app(const std::vector<std::string>& args) {
    std::vector<std::string> storage{"smlq_sfw"};
    storage.insert(storage.end(), args.begin(), args.end());
    std::vector<char*> argv;
    argv.reserve(storage.size());
    for (auto& a : storage)
        argv.push_back(a.data());
    CaptureStdout capture;
    const int code = app::run(static_cast<int>(argv.size()), std::span<char*>{argv});
    REQUIRE(code == 0);
    return capture.str();
}

} // namespace

TEST_CASE("cli: baked build metadata has the documented shape", "[app][cli]") {
    REQUIRE(ctre::match<R"(^\d+\.\d+\.\d+$)">(app::build::kVersion));
    const std::string_view build_type = app::build::kBuildType;
    REQUIRE((build_type == "Debug" || build_type == "Release" || build_type == "Unspecified"));
    REQUIRE_FALSE(app::build::kCompilerId.empty());
    REQUIRE_FALSE(app::build::kCompilerVersion.empty());
    REQUIRE_FALSE(app::build::kSystemName.empty());
    REQUIRE_FALSE(app::build::kSystemProcessor.empty());
}

TEST_CASE("cli: --version and -v print the build metadata and exit 0", "[app][cli]") {
    ScratchCwd cwd;
    const std::string expected = fmt::format(
        "smlq_sfw {}\nbuild_type={}\ncompiler={} {}\nsystem={} {}\n", app::build::kVersion, app::build::kBuildType,
        app::build::kCompilerId, app::build::kCompilerVersion, app::build::kSystemName, app::build::kSystemProcessor);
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
    /* Logger::Init throws on this path (app_test.cpp maps it to exit 3): returning before it is the proof. */
    std::filesystem::create_directory(cwd.dir / "smlq_sfw.log");
    REQUIRE(run_app({"--version"}) == app::version_text() + "\n");
    REQUIRE(std::filesystem::is_directory(cwd.dir / "smlq_sfw.log"));
}

TEST_CASE("cli: cli_text leaves an unflagged run alone", "[app][cli]") {
    std::vector<std::string> storage{"smlq_sfw", "--config", "x.json"};
    std::vector<char*> argv{storage.at(0).data(), storage.at(1).data(), storage.at(2).data()};
    REQUIRE_FALSE(app::cli_text(std::span<char*>{argv}).has_value());
}
