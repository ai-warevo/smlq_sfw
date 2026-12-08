/** @file test_prompt_thread.cpp Unit pins for the prompt thread's own mechanics — the one-pending-prompt drop, the
    stop gate, and a thread that is not revived after stop() — which the channel tests reach only through the
    receive loop, where TDLib asks for one credential at a time. The decisions behind the seam (what a value sends,
    what a missing one means) are test_auth_prompt.cpp's, through the channel. */

#include "auth/prompt_thread.hpp"

#include "channel_fixture.hpp"

#include <catch2/catch_test_macros.hpp>
#include <spdlog/spdlog.h>

#include <chrono>
#include <condition_variable>
#include <mutex>
#include <optional>
#include <stdexcept>
#include <stop_token>
#include <string>
#include <utility>
#include <vector>

namespace {

namespace ctg = aw::smlq_sfw::channel_tg;
using channel_tg_test::answer_from;
using channel_tg_test::kWait;
using channel_tg_test::LogCapture;
using channel_tg_test::SecretAnswer;
using ctg::AuthCredential;
using ctg::PromptThread;

/* A provider that answers at once and counts the asks. */
struct CountingProvider {
    std::mutex m;
    std::condition_variable cv;
    int asks = 0;

    SecretAnswer operator()(AuthCredential, std::stop_token) {
        {
            std::scoped_lock lock(m);
            ++asks;
        }
        cv.notify_all();
        return answer_from("answer");
    }

    [[nodiscard]] int taken() {
        std::scoped_lock lock(m);
        return asks;
    }
};

/* A provider that returns only once stop is requested, with an answer in hand: the operator who types the code at
   the very moment the service is told to stop. Deterministic — stop() itself is what ends the call. */
struct AnswersOnStop {
    std::mutex m;
    std::condition_variable cv;
    bool entered = false;
    bool stop_seen = false;

    SecretAnswer operator()(AuthCredential, std::stop_token stop) {
        std::stop_callback on_stop(stop, [this]() {
            /* request_stop() runs the callback synchronously on the stopping thread, which is blocked in join(). */
            std::scoped_lock lock(m);
            stop_seen = true;
            cv.notify_all();
        });
        std::unique_lock lock(m);
        entered = true;
        cv.notify_all();
        cv.wait(lock, [this]() { return stop_seen; });
        return answer_from("typed too late");
    }

    /* True once the thread is inside the provider, blocked on the stop. */
    bool wait_for_entered() {
        std::unique_lock lock(m);
        return cv.wait_for(lock, kWait, [this]() { return entered; });
    }
};

/* A seam that blocks until released, so the thread is busy with one prompt while the test does something else. */
struct HoldingSeam {
    std::mutex m;
    std::condition_variable cv;
    bool release = false;
    int calls = 0;

    void operator()(SecretAnswer) {
        {
            std::scoped_lock lock(m);
            ++calls;
        }
        cv.notify_all();
        std::unique_lock lock(m);
        cv.wait(lock, [this]() { return release; });
    }

    [[nodiscard]] int taken() {
        std::scoped_lock lock(m);
        return calls;
    }

    bool wait_for_calls(int n) {
        std::unique_lock lock(m);
        return cv.wait_for(lock, kWait, [this, n]() { return calls >= n; });
    }

    /* Lets the held seam return. Declared before the thread it is handed to, so a case that forgot to call it would
       hang in PromptThread::~PromptThread instead of skipping its assertions. */
    void open() {
        {
            std::scoped_lock lock(m);
            release = true;
        }
        cv.notify_all();
    }
};

/* Releases the seam however the case leaves: a held seam would otherwise hang PromptThread::~PromptThread. */
struct ReleaseOnExit {
    HoldingSeam& seam;
    ~ReleaseOnExit() { seam.open(); }
};

/* The thread takes a prompt the moment it is free, so "pending" is only ever a request that arrived while the
   thread was still in the previous prompt's seam — the shape of handle_auth_error's re-ask. */
TEST_CASE("prompt_thread: one prompt is pending at a time: a second request is dropped with a Warn naming both",
          "[channel_tg][unit][prompt]") {
    LogCapture log;
    CountingProvider provider;
    HoldingSeam seam;
    ReleaseOnExit on_exit{seam};
    PromptThread thread{[&provider](AuthCredential k, std::stop_token s) { return provider(k, s); }};
    const auto seam_fn = [&seam](SecretAnswer v) { seam(std::move(v)); };

    thread.request(AuthCredential::code, seam_fn);
    REQUIRE(seam.wait_for_calls(1));                   /* the thread is now busy in the first prompt's seam */
    thread.request(AuthCredential::password, seam_fn); /* accepted: the slot is free, the thread is not */
    thread.request(AuthCredential::code, seam_fn);     /* the slot is taken: dropped here */
    REQUIRE(log.wait_for_line(spdlog::level::warn,
                              "auth — prompt for 2FA password already pending, dropping login code request"));

    seam.open(); /* the first seam returns; the thread takes the password prompt and reaches its seam too */
    REQUIRE(seam.wait_for_calls(2));
    thread.stop();

    /* The dropped prompt never asked the operator and never reached the seam; the other two did both. */
    REQUIRE(provider.taken() == 2);
    REQUIRE(seam.taken() == 2);
}

/* stop() is requested while the operator is still typing: the answer that comes back is for a session being
   closed, so the thread zeroes it and hands nothing over. */
TEST_CASE("prompt_thread: an answer that arrives after stop() was requested is dropped, not handed over",
          "[channel_tg][unit][prompt]") {
    AnswersOnStop provider;
    PromptThread thread{[&provider](AuthCredential k, std::stop_token s) { return provider(k, s); }};
    std::vector<SecretAnswer> answers;

    thread.request(AuthCredential::password, [&answers](SecretAnswer v) { answers.push_back(std::move(v)); });
    REQUIRE(provider.wait_for_entered()); /* the operator is typing now: the gate, not the loop's exit, is under test */
    thread.stop(); /* joins the thread: the provider returns "typed too late" under the stop, the seam is skipped */

    REQUIRE(provider.stop_seen);
    REQUIRE(answers.empty());
}

/* A thread that was stopped before it was ever asked for anything is not revived by a later request: the loop
   observes the stop on its first wake-up and exits without running the seam. */
TEST_CASE("prompt_thread: a request after stop() is recorded but never run", "[channel_tg][unit][prompt]") {
    CountingProvider provider;
    HoldingSeam seam;
    ReleaseOnExit on_exit{seam};
    PromptThread thread{[&provider](AuthCredential k, std::stop_token s) { return provider(k, s); }};

    thread.stop();
    thread.request(AuthCredential::code, [&seam](SecretAnswer v) { seam(std::move(v)); });
    thread.stop(); /* joins the thread the request started */

    REQUIRE(provider.taken() == 0);
    REQUIRE(seam.taken() == 0);
}

/* The seam reaches the tracker and the bus, so it can throw. That must not leave a std::thread — which ends the
   process — and must not end the thread either: the next prompt still runs and stop() still joins. */
namespace {

struct ThrowingSeam {
    std::mutex m;
    std::condition_variable cv;
    int calls = 0;

    void operator()(SecretAnswer) {
        std::unique_lock lock(m);
        ++calls;
        cv.notify_all();
        if (calls == 1) throw std::runtime_error("the bus refused the submission");
    }

    bool wait_for_calls(int n) {
        std::unique_lock lock(m);
        return cv.wait_for(lock, kWait, [this, n]() { return calls >= n; });
    }
};

} // namespace

TEST_CASE("prompt_thread: a seam that throws is logged and the thread takes the next prompt",
          "[channel_tg][unit][prompt][log]") {
    LogCapture log;
    CountingProvider provider;
    ThrowingSeam seam;
    PromptThread thread{[&provider](AuthCredential k, std::stop_token s) { return provider(k, s); }};
    const auto seam_fn = [&seam](SecretAnswer v) { seam(std::move(v)); };

    thread.request(AuthCredential::code, seam_fn);
    REQUIRE(seam.wait_for_calls(1));
    REQUIRE(log.wait_for_line(spdlog::level::err, "auth — the login code seam threw"));
    REQUIRE(log.line_containing(spdlog::level::err, "seam threw").contains("the bus refused the submission"));

    /* Lifecycle intact: the thread took the second prompt instead of dying with the exception. */
    thread.request(AuthCredential::password, seam_fn);
    REQUIRE(seam.wait_for_calls(2));
    thread.stop();

    REQUIRE(provider.taken() == 2);
}

} // namespace
