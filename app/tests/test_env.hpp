/** @file test_env.hpp set_env / unset_env for each host; test support only */

/* Hand-written guard: llvm-header-guard only derives guards from include/ paths, which a test header does not have. */
#ifndef APP_TESTS_TEST_ENV_HPP
#define APP_TESTS_TEST_ENV_HPP

/* Test support for app/tests: the two OS seams the tests need — the environment and a captured stdout — each
   spelled once for its host in lib/shared/platform, so this header carries no #ifdef _WIN32 (AGENTS.md). It
   only turns a platform result into a Catch2 assertion; production code never includes it. */

#include "platform/env.hpp"
#include "platform/fd_stream.hpp"

#include <catch2/catch_test_macros.hpp>

#include <cstdio>
#include <filesystem>
#include <string>

namespace plat = aw::smlq_sfw::platform;

namespace smlq_test {

/* Sets `key` to `value`. */
inline void set_env(std::string_view key, std::string_view value) {
    REQUIRE(plat::set_env(key, value));
}

/* Removes `key` from the environment. */
inline void unset_env(std::string_view key) {
    REQUIRE(plat::unset_env(key));
}

/* Redirects C-level stdout (what fmt::print writes to) into a file for the object's lifetime and restores the
   previous descriptor afterwards, so Catch2's own output keeps reaching the console. */
class CaptureStdout {
public:
    CaptureStdout()
        : capture_(stdout, std::filesystem::temp_directory_path() / "smlq_test_capture.txt") {
        REQUIRE(capture_.valid());
    }

    [[nodiscard]] std::string str() const { return capture_.contents(); }

private:
    plat::CaptureStream capture_;
};

} // namespace smlq_test

#endif // APP_TESTS_TEST_ENV_HPP
