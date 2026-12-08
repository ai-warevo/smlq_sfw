/** @file prompt_thread.cpp The prompt thread: one pending prompt, the wake-up, the stop token, the join — every
    decision stays with the channel's seam */

#include "prompt_thread.hpp"

#include "telemetry/logger.hpp"

#include <exception>
#include <optional>
#include <string>
#include <utility>

namespace tel = aw::smlq_sfw::telemetry;

namespace aw::smlq_sfw::channel_tg {

namespace {

/* Zeroes a buffer we own before releasing it. Volatile stores are the portable way to keep the optimizer from
   eliding the writes. ponytail: bytes already in the tty buffer and TDLib's copy are out of reach — add
   explicit_bzero/mlock only if memory scraping enters the threat model. */
void secure_clear(std::string& secret) noexcept {
    for (volatile char& c : secret)
        c = '\0';
    secret.clear();
}

} // namespace

const char* credential_name(AuthCredential kind) noexcept {
    return kind == AuthCredential::code ? "login code" : "2FA password";
}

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

/* Runs on the prompt thread, without mutex_ held. The credential itself is never logged. */
void PromptThread::run(AuthCredential kind, const prompt_seam_fn& seam) {
    const char* what = credential_name(kind);
    std::optional<std::string> value;
    try {
        value = auth_input_(kind, stop_.get_token());
    } catch (const std::exception& e) {
        tel::Error("channel_tg: auth input for {} threw: {}", what, e.what());
    }
    /* Stop requested means the channel is going down: the answer would be for a session being closed, so it is
       dropped rather than handed over — neither submitted nor reported as a failure. */
    const bool stopping = stop_.stop_requested();
    if (!stopping) seam(value);
    if (value) secure_clear(*value);
}

} // namespace aw::smlq_sfw::channel_tg
