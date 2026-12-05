#include "telemetry/logger.hpp"

#include <catch2/catch_test_macros.hpp>
#include <ctre.hpp>
#include <fmt/core.h>
#include <spdlog/spdlog.h>

#include <cstddef>
#include <filesystem>
#include <fstream>
#include <iterator>
#include <string>

namespace aw::smlq_sfw::telemetry {

TEST_CASE("telemetry: logger initializes and logs", "[telemetry]") {
    Logger::Init("test");

    // Template-struct syntax: instantiates struct, runs in constructor
    Info("test message {}", 42);
    Debug("debug {}", "hello");

    Logger::Shutdown();
    SUCCEED();
}

TEST_CASE("telemetry: ShouldLog respects level", "[telemetry]") {
    Logger::Init("test");
    Logger::SetLevel(LogLevel::Warn);

    REQUIRE_FALSE(Logger::ShouldLog(LogLevel::Debug));
    REQUIRE(Logger::ShouldLog(LogLevel::Error));

    Logger::Shutdown();
}

TEST_CASE("telemetry: every level logs and maps through ShouldLog", "[telemetry]") {
    Logger::Init("test");
    Logger::SetLevel(LogLevel::Trace);

    Trace("t {}", 1);
    Debug("d {}", 2);
    Info("i {}", 3);
    Warn("w {}", 4);
    Error("e {}", 5);
    Critical("c {}", 6);

    for (auto lvl :
         {LogLevel::Trace, LogLevel::Debug, LogLevel::Info, LogLevel::Warn, LogLevel::Error, LogLevel::Critical}) {
        REQUIRE(Logger::ShouldLog(lvl));
    }
    Logger::Shutdown();
}

TEST_CASE("telemetry: SetLevel filters lower levels for each threshold", "[telemetry]") {
    Logger::Init("test");

    Logger::SetLevel(LogLevel::Critical);
    REQUIRE_FALSE(Logger::ShouldLog(LogLevel::Error));
    REQUIRE(Logger::ShouldLog(LogLevel::Critical));

    Logger::SetLevel(LogLevel::Error);
    REQUIRE_FALSE(Logger::ShouldLog(LogLevel::Warn));
    REQUIRE(Logger::ShouldLog(LogLevel::Error));

    Logger::SetLevel(LogLevel::Info);
    REQUIRE_FALSE(Logger::ShouldLog(LogLevel::Debug));
    REQUIRE(Logger::ShouldLog(LogLevel::Info));

    Logger::SetLevel(LogLevel::Debug);
    REQUIRE_FALSE(Logger::ShouldLog(LogLevel::Trace));
    REQUIRE(Logger::ShouldLog(LogLevel::Debug));

    Logger::Shutdown();
}

TEST_CASE("telemetry: filtered-out messages skip formatting", "[telemetry]") {
    Logger::Init("test");
    Logger::SetLevel(LogLevel::Critical);
    Trace("dropped {}", 1);
    Debug("dropped {}", 2);
    Info("dropped {}", 3);
    Warn("dropped {}", 4);
    Error("dropped {}", 5);
    Logger::Shutdown();
    SUCCEED();
}

} // namespace aw::smlq_sfw::telemetry

namespace aw::smlq_sfw::telemetry {

TEST_CASE("telemetry: logging after Shutdown is dropped, never a crash", "[telemetry][shutdown]") {
    Logger::Init("test");
    Logger::Shutdown();

    REQUIRE_FALSE(Logger::ShouldLog(LogLevel::Critical));
    Trace("t {}", 1);
    Debug("d {}", 2);
    Info("i {}", 3);
    Warn("w {}", 4);
    Error("e {}", 5);
    Critical("c {}", 6);
    Logger::SetLevel(LogLevel::Debug);
    Logger::Shutdown(); /* idempotent */

    /* A fresh Init revives logging for the rest of the process. */
    Logger::Init("test");
    REQUIRE(Logger::ShouldLog(LogLevel::Critical));
    Logger::Shutdown();
}

namespace {

namespace fs = std::filesystem;

/* A scratch directory per test: the tests in this file share fixed paths and run serially (RESOURCE_LOCK). */
struct ScratchLog {
    fs::path dir = fs::temp_directory_path() / "smlq_sfw_logger_test";
    fs::path file = dir / "service.log";
    /* spdlog keeps the extension: the rotated files are service.1.log, service.2.log, … */
    [[nodiscard]] fs::path rotated(std::size_t index) const { return dir / fmt::format("service.{}.log", index); }
    ScratchLog() {
        fs::remove_all(dir);
        fs::create_directories(dir);
    }
    ~ScratchLog() { fs::remove_all(dir); }
    ScratchLog(const ScratchLog&) = delete;
    ScratchLog& operator=(const ScratchLog&) = delete;
};

std::string slurp(const fs::path& path) {
    std::ifstream in(path);
    return {std::istreambuf_iterator<char>(in), std::istreambuf_iterator<char>()};
}

std::size_t sink_count() {
    return spdlog::default_logger()->sinks().size();
}

} // namespace

/* An empty path is stdout only by configuration; a file that cannot be opened — here a directory, which no
   platform opens for writing — is the read-only-rootfs case of compose.prod.yml: a Warn on the console sink, and
   the process goes on. The file used to be opened in the working directory, which the test had to switch to. */
TEST_CASE("telemetry: an empty path or an unopenable file leaves a console-only logger", "[telemetry][file]") {
    ScratchLog scratch;
    Logger::Init("test");

    Logger::OpenFile("", 16, 3);
    REQUIRE(sink_count() == 1);

    fs::create_directory(scratch.file);
    Logger::OpenFile(scratch.file, 16, 3);
    REQUIRE(sink_count() == 1);
    REQUIRE(Logger::ShouldLog(LogLevel::Warn));
    Logger::Shutdown();
}

/* The file sink appends and rotates: a restart keeps the previous run's records — the evidence of the crash that
   caused it — and the disk cost is bounded by the size and the count. Every record carries the thread id. */
TEST_CASE("telemetry: the file sink appends across restarts, rotates within its bounds and flushes at Warn",
          "[telemetry][file]") {
    ScratchLog scratch;
    Logger::Init("test");
    Logger::SetLevel(LogLevel::Warn);
    Logger::OpenFile(scratch.file, 1, 2);
    REQUIRE(sink_count() == 2);
    REQUIRE_FALSE(Logger::ShouldLog(LogLevel::Info)); /* the level in effect survives OpenFile() */
    Logger::SetLevel(LogLevel::Trace);

    /* Records of 400 KB exceed 1 MB at the third, which rotates the first two away; the fifth rotates again. */
    const std::string bulk(400 * 1024, 'x');
    for (const auto* marker : {"one", "two", "three", "four", "five"}) {
        Info("{} {}", marker, bulk);
    }
    REQUIRE(slurp(scratch.file).contains("five"));
    REQUIRE_FALSE(slurp(scratch.file).contains("four"));
    REQUIRE(slurp(scratch.rotated(1)).contains("four"));
    REQUIRE(slurp(scratch.rotated(2)).contains("one"));
    /* The count bounds the disk: the third rotation overwrites the oldest file instead of adding a fourth. */
    Info("six {}", bulk);
    Info("seven {}", bulk);
    REQUIRE_FALSE(fs::exists(scratch.rotated(3)));
    REQUIRE_FALSE(slurp(scratch.rotated(2)).contains("one"));
    REQUIRE(slurp(scratch.rotated(2)).contains("three"));

    /* Below Warn a record may still be in the stdio buffer; a Warn writes everything through. */
    Info("buffered until the next Warn");
    Warn("flushed at warn");
    REQUIRE(slurp(scratch.file).contains("buffered until the next Warn"));
    REQUIRE(slurp(scratch.file).contains("flushed at warn"));
    Logger::Shutdown();

    /* The next start appends: what the previous run wrote last is still there. */
    Logger::Init("test");
    Logger::SetLevel(LogLevel::Trace);
    Logger::OpenFile(scratch.file, 1, 2);
    Info("after the restart");
    Logger::Shutdown();
    const auto log = slurp(scratch.file);
    REQUIRE(log.contains("flushed at warn"));
    REQUIRE(log.contains("after the restart"));
    /* The last record: [time] [thread id] [level] [source] message. Matched on the line alone: the file is over a
       megabyte, and Catch2 cannot print a ctre result, so the match is a bool before it is asserted. */
    const auto line = log.substr(log.rfind('\n', log.size() - 2) + 1);
    const bool shaped = ctre::search<R"re(\] \[\d+\] \[info\] \[\S+:\d+\] after the restart\n$)re">(line);
    REQUIRE(shaped);
}

} // namespace aw::smlq_sfw::telemetry
