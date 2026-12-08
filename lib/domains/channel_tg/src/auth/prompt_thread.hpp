/** @file prompt_thread.hpp The prompt thread: one pending prompt, the wake-up, the stop token, the join — every
    decision stays with the channel's seam */

/* Private to channel_tg. The guard is hand-written: llvm-header-guard derives guards from include/ paths, which a
   header outside include/ does not have. */
#ifndef CHANNEL_TG_SRC_PROMPT_THREAD_HPP
#define CHANNEL_TG_SRC_PROMPT_THREAD_HPP

#include "auth/credential.hpp"

#include "platform/secret_string.hpp"

#include <condition_variable>
#include <functional>
#include <mutex>
#include <optional>
#include <stop_token>
#include <thread>
#include <utility>

namespace aw::smlq_sfw::channel_tg {

/* What the thread hands back per prompt: the operator's answer in a container that wipes itself, or std::nullopt when
   none came. The thread moves the answer in, so the seam is its one owner while it runs and the container wipes the
   bytes when the seam returns; the channel's seam decides what either means. */
using prompt_seam_fn = std::function<void(std::optional<platform::SecretString> value)>;

/* One lazily started thread that asks the operator for a credential off the receive thread, so TDLib keeps being
   received while the operator thinks and stop() stays bounded. The thread owns the mechanics — one pending prompt,
   the wake-up, the stop token the provider sees, the join — and the channel owns every decision: what TDLib request
   a value becomes and what a missing one means, through the seam it passes with each request. Never logs the
   credential. */
class PromptThread {
public:
    /* The provider is asked on this thread with the thread's own stop token; it must return promptly once stop is
       requested, because stop() joins this thread. */
    explicit PromptThread(auth_input_fn auth_input);
    ~PromptThread();

    PromptThread(const PromptThread&) = delete;
    PromptThread(PromptThread&&) = delete;
    PromptThread& operator=(const PromptThread&) = delete;
    PromptThread& operator=(PromptThread&&) = delete;

    /* Records the prompt and wakes the thread, starting it on the first request. One pending prompt at a time: a
       second request before the thread took the first is dropped with a Warn naming both kinds, because TDLib asks
       for one credential at a time and a second answer would be for a stale state. */
    void request(AuthCredential kind, prompt_seam_fn seam);

    /* Idempotent. Requests stop, wakes the thread and joins it without the mutex held: the loop has to re-acquire
       the mutex to observe the stop. Bounded by how fast the provider honours the token. */
    void stop();

private:
    void loop();
    void run(AuthCredential kind, const prompt_seam_fn& seam);

    auth_input_fn auth_input_;
    /* Guards pending_ and thread_; the provider and the seam run without it. */
    std::mutex mutex_;
    std::condition_variable cv_;
    std::optional<std::pair<AuthCredential, prompt_seam_fn>> pending_;
    std::stop_source stop_;
    std::thread thread_;
};

} // namespace aw::smlq_sfw::channel_tg

#endif // CHANNEL_TG_SRC_PROMPT_THREAD_HPP
