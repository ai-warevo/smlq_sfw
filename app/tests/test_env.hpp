/* Hand-written guard: llvm-header-guard only derives guards from include/ paths, which a test header does not have. */
#ifndef APP_TESTS_TEST_ENV_HPP // NOLINT(llvm-header-guard)
#define APP_TESTS_TEST_ENV_HPP

/* Test support for app/tests: the two OS seams the tests need, spelled for each host. Production code never
   includes this file; the POSIX/Win32 split lives here so no test carries an #ifdef _WIN32 block (AGENTS.md).
   The Makefile's lint probe does not see tests/, so this header is covered only by compiling on both hosts. */

#include <catch2/catch_test_macros.hpp>

#include <cstdio>
#include <filesystem>
#include <fstream>
#include <memory>
#include <string>

#ifdef _WIN32
#include <io.h>
#else
#include <unistd.h>
#endif

namespace smlq_test {

/* Sets `key` to `value`. */
inline void set_env(const char* key, const char* value) {
#ifdef _WIN32
    /* MSVC's CRT has no setenv; _putenv_s is its equivalent. */
    REQUIRE(_putenv_s(key, value) == 0);
#else
    REQUIRE(::setenv(key, value, 1) == 0);
#endif
}

/* Removes `key` from the environment. */
inline void unset_env(const char* key) {
#ifdef _WIN32
    /* There is no _unsetenv_s: assigning the empty string removes the variable (UCRT documented behaviour). */
    REQUIRE(_putenv_s(key, "") == 0);
#else
    REQUIRE(::unsetenv(key) == 0);
#endif
}

/* Redirects C-level stdout (what fmt::print writes to) into a file for the object's lifetime and restores the
   previous descriptor afterwards, so Catch2's own output keeps reaching the console. */
class CaptureStdout {
public:
    CaptureStdout() {
        file_ = std::filesystem::temp_directory_path() / "smlq_test_capture.txt";
        /* unique_ptr owns the FILE so the only fclose is its deleter (the owning-memory check wants that). */
        const std::unique_ptr<std::FILE, int (*)(std::FILE*)> handle(std::fopen(file_.string().c_str(), "w"),
                                                                     &std::fclose);
        REQUIRE(handle != nullptr);
        saved_ = dup_fd(stdout_fd());
        REQUIRE(saved_ >= 0);
        REQUIRE(dup2_fd(fileno_fd(handle.get()), stdout_fd()) >= 0);
    }
    ~CaptureStdout() {
        std::fflush(stdout);
        dup2_fd(saved_, stdout_fd());
        close_fd(saved_);
        std::filesystem::remove(file_);
    }
    CaptureStdout(const CaptureStdout&) = delete;
    CaptureStdout& operator=(const CaptureStdout&) = delete;

    [[nodiscard]] std::string str() const {
        std::fflush(stdout);
        std::ifstream in(file_);
        return {std::istreambuf_iterator<char>(in), std::istreambuf_iterator<char>()};
    }

private:
    static int stdout_fd() {
#ifdef _WIN32
        return _fileno(stdout);
#else
        return STDOUT_FILENO;
#endif
    }
    static int fileno_fd(std::FILE* f) {
#ifdef _WIN32
        return _fileno(f);
#else
        return ::fileno(f);
#endif
    }
    static int dup_fd(int fd) {
#ifdef _WIN32
        return _dup(fd);
#else
        return ::dup(fd);
#endif
    }
    static int dup2_fd(int src, int dst) {
#ifdef _WIN32
        return _dup2(src, dst);
#else
        return ::dup2(src, dst);
#endif
    }
    static void close_fd(int fd) {
#ifdef _WIN32
        _close(fd);
#else
        ::close(fd);
#endif
    }

    std::filesystem::path file_;
    int saved_ = -1;
};

} // namespace smlq_test

#endif // APP_TESTS_TEST_ENV_HPP
