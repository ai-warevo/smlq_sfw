/** @file posix_test.cpp Only where the POSIX half is compiled */

#include "platform/console_line.hpp"
#include "platform/private_dir.hpp"
#include "platform/process.hpp"
#include "platform/secret_string.hpp"

#include <catch2/catch_test_macros.hpp>

#include <array>
#include <atomic>
#include <csignal>
#include <filesystem>
#include <fstream>
#include <optional>
#include <signal.h> // NOLINT(hicpp-deprecated-headers,modernize-deprecated-headers)
#include <stop_token>
#include <string>
#include <sys/time.h>
#include <unistd.h>

/* POSIX-only behaviour: these helpers are backed by poll()/posix_spawnp()/chmod()/waitpid() here, and the
 * assertions that need a real implementation live in this file, which CMake builds only on POSIX. */

namespace plat = aw::smlq_sfw::platform;
namespace fs = std::filesystem;

TEST_CASE("platform: run_command returns the exit code of the program it started", "[platform][process]") {
    REQUIRE(plat::run_command({"true"}) == 0);
    REQUIRE(plat::run_command({"false"}) == 1);
}

TEST_CASE("platform: run_command rejects an empty argument vector", "[platform][process]") {
    REQUIRE(plat::run_command({}) < 0);
}

namespace {

/* A signal handler reaches lock-free state only: this is the counter it bumps. */
std::atomic<int> g_alarms{0}; // NOLINT(cppcoreguidelines-avoid-non-const-global-variables)

void count_alarm(int) noexcept {
    g_alarms.fetch_add(1, std::memory_order_relaxed);
}

} // namespace

TEST_CASE("platform: run_command retries waitpid after a signal interrupts it", "[platform][process]") {
    /* The handler is installed without SA_RESTART, like the shutdown handlers the application installs: the timer
     * stops waitpid with EINTR while the child is still running, and the child would go unreaped without the retry
     * — the very zombie that a nested waitpid cannot see. The child lives a second, the alarm arrives after 100 ms:
     * comfortably inside the wait on any runner. */
    struct sigaction action{};
    action.sa_handler = count_alarm;
    sigemptyset(&action.sa_mask);
    action.sa_flags = 0;
    struct sigaction previous{};
    REQUIRE(::sigaction(SIGALRM, &action, &previous) == 0);

    g_alarms.store(0, std::memory_order_relaxed);
    struct itimerval timer{};
    timer.it_value.tv_usec = 100'000;
    REQUIRE(::setitimer(ITIMER_REAL, &timer, nullptr) == 0);

    const int code = plat::run_command({"sh", "-c", "sleep 1"});

    timer.it_value = {};
    timer.it_interval = {};
    REQUIRE(::setitimer(ITIMER_REAL, &timer, nullptr) == 0);
    REQUIRE(::sigaction(SIGALRM, &previous, nullptr) == 0);

    REQUIRE(code == 0);
    REQUIRE(g_alarms.load() == 1);
}

namespace {

fs::path private_dir_scratch(const char* name) {
    const auto dir = fs::temp_directory_path() / name;
    fs::remove_all(dir);
    return dir;
}

/* The permission bits of `dir` as a mode, without the type bits status() may carry. */
fs::perms mode_of(const fs::path& dir) {
    return fs::status(dir).permissions() & fs::perms::mask;
}

constexpr auto kOpenToAll = fs::perms::owner_all | fs::perms::group_all | fs::perms::others_all;

} // namespace

TEST_CASE("platform: ensure_private_directory creates the directory as 0700", "[platform][private_dir]") {
    const auto dir = private_dir_scratch("smlq_platform_private_dir_test");

    const auto result = plat::ensure_private_directory(dir / "inner");

    REQUIRE(result);
    REQUIRE(result->created);
    REQUIRE_FALSE(result->tightened);
    REQUIRE(mode_of(dir / "inner") == fs::perms::owner_all);
    fs::remove_all(dir);
}

TEST_CASE("platform: ensure_private_directory restricts an existing directory open to others",
          "[platform][private_dir]") {
    const auto dir = private_dir_scratch("smlq_platform_private_dir_test");
    REQUIRE(fs::create_directory(dir));
    std::error_code ec;
    fs::permissions(dir, kOpenToAll, fs::perm_options::replace, ec);
    REQUIRE(ec == std::error_code{});
    REQUIRE(mode_of(dir) == kOpenToAll);

    const auto result = plat::ensure_private_directory(dir);

    REQUIRE(result);
    REQUIRE_FALSE(result->created);
    REQUIRE(result->tightened);
    REQUIRE(mode_of(dir) == fs::perms::owner_all);

    /* Private already: the second pass has nothing to report. */
    const auto again = plat::ensure_private_directory(dir);
    REQUIRE(again);
    REQUIRE_FALSE(again->created);
    REQUIRE_FALSE(again->tightened);
    fs::remove_all(dir);
}

TEST_CASE("platform: ensure_private_directory reports a regular file in its place", "[platform][private_dir]") {
    const auto file = private_dir_scratch("smlq_platform_private_dir_file_test");
    std::ofstream{file} << "not a directory";

    const auto result = plat::ensure_private_directory(file);

    REQUIRE_FALSE(result);
    REQUIRE(fs::is_regular_file(file)); /* nothing was replaced or removed */
    fs::remove_all(file);
}

namespace {

/* Feeds `input` to read_console_line through a pipe and returns what it read; nullopt when it read nothing.
 * fds[0] is the read end, fds[1] the write end. */
std::optional<plat::SecretString> read_from_pipe(const std::string& input) {
    std::array<int, 2> fds{};
    REQUIRE(::pipe(fds.data()) == 0);
    REQUIRE(::write(std::get<1>(fds), input.data(), input.size()) == static_cast<ssize_t>(input.size()));
    ::close(std::get<1>(fds));

    const int saved_stdin = ::dup(STDIN_FILENO);
    REQUIRE(saved_stdin >= 0);
    REQUIRE(::dup2(std::get<0>(fds), STDIN_FILENO) == STDIN_FILENO);
    ::close(std::get<0>(fds));

    auto line = plat::read_console_line(std::stop_source{}.get_token());

    REQUIRE(::dup2(saved_stdin, STDIN_FILENO) == STDIN_FILENO);
    ::close(saved_stdin);
    return line;
}

} // namespace

TEST_CASE("platform: read_console_line reads a line from a pipe and strips CRLF", "[platform][console]") {
    const auto line = read_from_pipe("hello\r\n");
    /* One expression: the lint follows the short-circuit, not a REQUIRE on a line above. */
    REQUIRE((line.has_value() && line->view() == "hello"));
}

TEST_CASE("platform: read_console_line returns nullopt at end of input", "[platform][console]") {
    REQUIRE_FALSE(read_from_pipe("").has_value());
}

/* 1 KiB is the bound: the longest accepted answer is exactly that, one more byte is a paste accident. */
TEST_CASE("platform: read_console_line refuses a line longer than 1 KiB", "[platform][console]") {
    const auto at_limit = read_from_pipe(std::string(1024, 'x') + "\r\n");
    REQUIRE((at_limit.has_value() && at_limit->view().size() == 1024));
    REQUIRE_FALSE(read_from_pipe(std::string(1025, 'x') + "\r\n").has_value());
}
