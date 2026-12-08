/** @file prompt_thread.cpp The prompt thread: one pending prompt, the wake-up, the stop token, the join — every
    decision stays with the channel's seam */

#include "auth/prompt_thread.hpp"

#include "telemetry/logger.hpp"

#include <exception>
#include <optional>
#include <utility>

namespace tel = aw::smlq_sfw::telemetry;

namespace aw::smlq_sfw::channel_tg {

PromptThread::PromptThread(auth_input_fn auth_input)
    : auth_input_(std::move(auth_input)) {}

PromptThread::~PromptThread() {
    /* A channel destroyed without stop() must not leave a thread running against destroyed members. */
    stop();
}

void PromptThread::request(AuthCredential kind, prompt_seam_fn seam) {
    std::scoped_lock lock(mutex_);
    if (pending_) {
        tel::Warn("channel_tg: auth — prompt for {} already pending, dropping {} request",
                  credential_name(pending_->first), credential_name(kind));
        return;
    }
    pending_ = std::pair{kind, std::move(seam)};
    if (!thread_.joinable()) thread_ = std::thread([this]() { loop(); });
    cv_.notify_all();
}

void PromptThread::stop() {
    std::unique_lock lock(mutex_);
    stop_.request_stop();
    cv_.notify_all();
    const bool joinable = thread_.joinable();
    lock.unlock();
    if (joinable) thread_.join();
}

void PromptThread::loop() {
    tel::Debug("channel_tg: auth prompt thread started");
    std::unique_lock lock(mutex_);
    while (!stop_.stop_requested()) {
        cv_.wait(lock, [this]() { return stop_.stop_requested() || pending_.has_value(); });
        if (stop_.stop_requested()) break;
        /* The wait's predicate returns with a prompt pending or stop requested; the break above took the latter. */
        // NOLINTNEXTLINE(bugprone-unchecked-optional-access) — guaranteed by the predicate, see above
        auto [kind, seam] = *pending_;
        pending_.reset();
        lock.unlock();
        run(kind, seam);
        lock.lock();
    }
    tel::Debug("channel_tg: auth prompt thread exited");
}

/* Runs on the prompt thread, without mutex_ held. The credential itself is never logged; the answer moves into the
   seam, which is its one owner, and the container wipes the bytes when the seam returns. The seam can reach the
   tracker and the bus, so it gets the thread's boundary too: a throw would leave a std::thread, and one prompt
   failing is not the channel's end — the loop takes the next. */
void PromptThread::run(AuthCredential kind, const prompt_seam_fn& seam) {
    const char* what = credential_name(kind);
    std::optional<platform::SecretString> value;
    try {
        value = auth_input_(kind, stop_.get_token());
    } catch (const std::exception& e) {
        tel::Error("channel_tg: auth input for {} threw: {}", what, e.what());
    }
    /* Stop requested means the channel is going down: the answer would be for a session being closed, so it is
       dropped rather than handed over — neither submitted nor reported as a failure. */
    if (stop_.stop_requested()) return;
    try {
        seam(std::move(value));
    } catch (const std::exception& e) {
        tel::Error("channel_tg: auth — the {} seam threw: {}", what, e.what());
    } catch (...) {
        tel::Error("channel_tg: auth — the {} seam threw an unknown exception", what);
    }
}

} // namespace aw::smlq_sfw::channel_tg
