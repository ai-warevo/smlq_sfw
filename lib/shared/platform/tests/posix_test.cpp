#include "platform/console_line.hpp"
#include "platform/process.hpp"

#include <catch2/catch_test_macros.hpp>

#include <array>
#include <optional>
#include <stop_token>
#include <string>
#include <unistd.h>

/* POSIX-only behaviour: these helpers are backed by poll()/posix_spawnp() here and are fail-closed stubs on
 * Win32, so the assertions that need a real implementation live in this file, which CMake builds only on POSIX. */

namespace plat = aw::smlq_sfw::platform;

TEST_CASE("platform: run_command returns the exit code of the program it started", "[platform][process]") {
    REQUIRE(plat::run_command({"true"}) == 0);
    REQUIRE(plat::run_command({"false"}) == 1);
}

TEST_CASE("platform: run_command rejects an empty argument vector", "[platform][process]") {
    REQUIRE(plat::run_command({}) < 0);
}

namespace {

/* Feeds `input` to read_console_line through a pipe and returns what it read; nullopt when it read nothing.
 * fds[0] is the read end, fds[1] the write end. */
std::optional<std::string> read_from_pipe(const std::string& input) {
    std::array<int, 2> fds{};
    REQUIRE(::pipe(fds.data()) == 0);
    REQUIRE(::write(std::get<1>(fds), input.data(), input.size()) == static_cast<ssize_t>(input.size()));
    ::close(std::get<1>(fds));

    const int saved_stdin = ::dup(STDIN_FILENO);
    REQUIRE(saved_stdin >= 0);
    REQUIRE(::dup2(std::get<0>(fds), STDIN_FILENO) == STDIN_FILENO);
    ::close(std::get<0>(fds));

    const auto line = plat::read_console_line(std::stop_source{}.get_token());

    REQUIRE(::dup2(saved_stdin, STDIN_FILENO) == STDIN_FILENO);
    ::close(saved_stdin);
    return line;
}

} // namespace

TEST_CASE("platform: read_console_line reads a line from a pipe and strips CRLF", "[platform][console]") {
    REQUIRE(read_from_pipe("hello\r\n") == std::optional<std::string>("hello"));
}

TEST_CASE("platform: read_console_line returns nullopt at end of input", "[platform][console]") {
    REQUIRE_FALSE(read_from_pipe("").has_value());
}
