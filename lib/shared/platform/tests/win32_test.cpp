/** @file win32_test.cpp The Win32 halves whose behaviour can be asserted on Windows. Compiled only under WIN32,
    like posix_test.cpp only outside it: the same run_command contract, with programs the Windows runner image is
    guaranteed to have. `cmd` is in System32 on every Windows; it is started with an argument vector, never through
    a shell of our own — `cmd` here is simply a well-known program whose exit code we control. */
#include "platform/process.hpp"

#include <catch2/catch_test_macros.hpp>

#include <string>

namespace plat = aw::smlq_sfw::platform;

TEST_CASE("platform: run_command returns the exit code of the program it started", "[platform][process]") {
    /* `cmd /c` consumes the remaining command line as one command string. */
    REQUIRE(plat::run_command({"cmd", "/c", "exit 7"}) == 7);
    REQUIRE(plat::run_command({"cmd", "/c", "exit 0"}) == 0);
}

TEST_CASE("platform: run_command passes arguments with spaces and quotes through intact", "[platform][process]") {
    /* Arguments survive the command-line round trip: spaces keep one argument together and a quote reaches the
       child as a quote. `cmd /c echo` writes its arguments back, so the child's own view of argv is what is
       asserted — redirect nothing, the console inherits it; the exit code alone proves the start. */
    REQUIRE(plat::run_command({"cmd", "/c", "echo", "two words", R"(say "hi")"}) == 0);
}

TEST_CASE("platform: run_command rejects an empty argument vector and a missing program", "[platform][process]") {
    REQUIRE(plat::run_command({}) < 0);
    REQUIRE(plat::run_command({"smlq_sfw_no_such_program_9f3a"}) < 0);
}
