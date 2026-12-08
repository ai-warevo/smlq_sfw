/** @file platform_test.cpp On every host */

#include "platform/console_line.hpp"
#include "platform/console_utf8.hpp"
#include "platform/env.hpp"
#include "platform/fd_stream.hpp"
#include "platform/process.hpp"
#include "platform/signal.hpp"
#include "platform/terminal_echo.hpp"

#include <catch2/catch_test_macros.hpp>

#include <atomic>
#include <csignal>
#include <cstdio>
#include <filesystem>
#include <fstream>
#include <latch>
#include <optional>
#include <stop_token>
#include <string>
#include <thread>

namespace plat = aw::smlq_sfw::platform;

namespace {

/* A signal handler can only reach a global lock-free atomic: this is the one it writes. */
std::atomic<int> g_received{0}; // NOLINT(cppcoreguidelines-avoid-non-const-global-variables)

void record(int sig) noexcept {
    g_received.store(sig, std::memory_order_relaxed);
}

} // namespace

TEST_CASE("platform: ScopedSignalHandlers routes SIGINT and SIGTERM to the handler and restores the previous ones",
          "[platform][signal]") {
    /* A known previous disposition makes the restore observable. */
    const auto previous = std::signal(SIGTERM, SIG_IGN);
    REQUIRE(previous != SIG_ERR);
    {
        const plat::ScopedSignalHandlers handlers{record};
        g_received.store(0, std::memory_order_relaxed);
        REQUIRE(std::raise(SIGTERM) == 0);
        REQUIRE(g_received.load() == SIGTERM);

        /* SA_RESETHAND consumed the handler on the first delivery; re-arm SIGINT to prove the guard installed
         * both signals, not just the first one raised. */
        g_received.store(0, std::memory_order_relaxed);
        REQUIRE(std::raise(SIGINT) == 0);
        REQUIRE(g_received.load() == SIGINT);
    }
    /* Out of the scope, the disposition we had before is back. */
    REQUIRE(std::signal(SIGTERM, SIG_IGN) == SIG_IGN);
    REQUIRE(std::signal(SIGTERM, previous) != SIG_ERR);
    REQUIRE(std::signal(SIGINT, SIG_DFL) != SIG_ERR);
}

TEST_CASE("platform: reset_signal_handlers_to_default installs SIG_DFL", "[platform][signal]") {
    REQUIRE(std::signal(SIGTERM, SIG_IGN) != SIG_ERR);
    plat::reset_signal_handlers_to_default();
    REQUIRE(std::signal(SIGTERM, SIG_DFL) == SIG_DFL);
}

TEST_CASE("platform: enable_utf8_console is callable and harmless", "[platform][console]") {
    REQUIRE_NOTHROW(plat::enable_utf8_console());
}

TEST_CASE("platform: run_command reports a missing program as a negative exit code", "[platform][process]") {
    REQUIRE(plat::run_command({"smlq_sfw_no_such_binary"}) < 0);
}

TEST_CASE("platform: ScopedEchoOff is a no-op when disabled or without a terminal", "[platform][console]") {
    REQUIRE_NOTHROW(plat::ScopedEchoOff{false});
    REQUIRE_NOTHROW(plat::ScopedEchoOff{true}); /* stdin is not a tty under ctest */
}

TEST_CASE("platform: read_console_line returns nullopt once stop is requested", "[platform][console]") {
    std::stop_source stop;
    stop.request_stop();
    REQUIRE_FALSE(plat::read_console_line(stop.get_token()).has_value());
}

TEST_CASE("platform: read_console_line is interrupted by stop while waiting for input", "[platform][console]") {
    /* Nothing writes stdin here, so the call would spin in its 100 ms poll loop forever without the stop. The
     * assertion runs on the main thread: Catch2 macros must not be used from another thread. */
    std::stop_source stop;
    std::optional<std::string> result;
    std::latch reading{1};
    std::thread reader([&] {
        reading.count_down();
        result = plat::read_console_line(stop.get_token());
    });
    reading.wait();
    stop.request_stop();
    reader.join();
    REQUIRE_FALSE(result.has_value());
}

TEST_CASE("platform: the environment is set, read back and removed", "[platform][env]") {
    /* A name no other test or host sets, so an absent value means absent. */
    constexpr std::string_view key = "SMLQ_SFW_PLATFORM_TEST_VALUE";
    REQUIRE_FALSE(plat::get_env(key).has_value());
    REQUIRE(plat::set_env(key, "present"));
    REQUIRE(plat::get_env(key) == std::optional<std::string>{"present"});
    REQUIRE(plat::unset_env(key));
    REQUIRE_FALSE(plat::get_env(key).has_value());
}

TEST_CASE("platform: CaptureStream reads what the C stream wrote and restores it on destruction", "[platform][fd]") {
    const auto file = std::filesystem::temp_directory_path() / "smlq_platform_capture.txt";
    std::string seen;
    {
        const plat::CaptureStream capture(stdout, file);
        REQUIRE(capture.valid());
        REQUIRE(std::fputs("through the descriptor\n", stdout) >= 0);
        seen = capture.contents();
    }
    REQUIRE(seen == "through the descriptor\n");
    /* The temporary file went with the capture, and stdout is itself again: the fd count is back to one. */
    REQUIRE_FALSE(std::filesystem::exists(file));
    REQUIRE(std::fflush(stdout) == 0);
}

TEST_CASE("platform: CaptureStream on an unopenable path is invalid and leaves the stream alone", "[platform][fd]") {
    /* A path under a regular file cannot be created: the capture reports it instead of redirecting anything. */
    const auto blocker = std::filesystem::temp_directory_path() / "smlq_platform_blocker.txt";
    {
        std::ofstream out(blocker);
    }
    const plat::CaptureStream capture(stdout, blocker / "capture.txt");
    REQUIRE_FALSE(capture.valid());
    REQUIRE(capture.contents().empty());
    std::filesystem::remove(blocker);
}
