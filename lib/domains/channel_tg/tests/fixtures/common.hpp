/** @file common.hpp The aliases, constants, credential helpers, config builders and start gate every channel test
    fixture shares — test support, never public */

/* Hand-written guard: llvm-header-guard only derives guards from include/ paths, which a test header does not have. */
#ifndef CHANNEL_TG_TESTS_FIXTURES_COMMON_HPP
#define CHANNEL_TG_TESTS_FIXTURES_COMMON_HPP

/* Test support for channel_tg. Lives in tests/, not include/: it pulls TDLib in through the private client seam, so
   nothing outside the module's tests may include it. Everything is in channel_tg_test, a namespace a case file opens
   with `using namespace channel_tg_test;` inside its own anonymous namespace — so the aliases and helpers reach the
   cases and nothing else. Every case that drives the real channel starts from Fixture. */

#include "channel/tg_channel_factory.hpp"
#include "core/config.hpp"
#include "core/events/channel.hpp"
#include "core/events/messaging.hpp"
#include "core/telemetry/itelemetry.hpp"
#include "core/trace_id.hpp"
#include "platform/secret_string.hpp"

#include <chrono>
#include <condition_variable>
#include <cstdint>
#include <mutex>
#include <optional>
#include <stop_token>
#include <string>
#include <string_view>

namespace channel_tg_test {

namespace core = aw::smlq_sfw::core;
namespace ctg = aw::smlq_sfw::channel_tg;
namespace platform = aw::smlq_sfw::platform;

using aw::smlq_sfw::core::ChatId;
using aw::smlq_sfw::core::ConnectionState;
using aw::smlq_sfw::core::ErrorCode;
using aw::smlq_sfw::core::ReceiveStatus;
using aw::smlq_sfw::core::SendStatus;
using aw::smlq_sfw::core::TelegramConfig;
using aw::smlq_sfw::core::TraceId;
using aw::smlq_sfw::core::channel::Attachment;
using aw::smlq_sfw::core::channel::ChannelErrorEvent;
using aw::smlq_sfw::core::channel::MediaKind;
using aw::smlq_sfw::core::channel::MessageReceivedEvent;
using aw::smlq_sfw::core::channel::OutgoingMessage;
using aw::smlq_sfw::core::channel::SendMessageCommand;
using aw::smlq_sfw::core::channel::SendTypingCommand;

constexpr auto kWait = std::chrono::seconds{2};

constexpr std::int64_t kSelf = 1;
constexpr std::int64_t kHusband = 50;
constexpr std::int64_t kFriend = 60;
constexpr std::int64_t kChat = 500;
/* Telegram's clock for the whole fixture: the unix_time the fake TDLib reports before the session is ready, and the
   date of every message unless a test moves it. A host clock plays no part — the filter never reads one — so a
   "stale" or "fresh" message is one dated before or after this, by exactly as many seconds as the test says. */
constexpr std::int32_t kServerTime = 1'800'000'000; /* 2027-01-15T08:00:00Z, a round, documented instant */
/* Telegram's per-message text limit, in characters. */
constexpr std::size_t kLimit = 4096;

inline ctg::auth_input_fn no_console() {
    return [](ctg::AuthCredential, std::stop_token) -> std::optional<platform::SecretString> { return std::nullopt; };
}

/* The two sizes a sticker test never asks the channel to name: the thumbnail of a still sticker, and the Lottie
   animation an unstilled one carries instead of an image. */
constexpr std::uint64_t kStickerThumbnailBytes = 4096;
constexpr std::uint64_t kStickerAnimationBytes = 2048;

/* The operator's answer as it crosses the prompt seam: one container, wiped when its last owner drops it. */
using SecretAnswer = std::optional<platform::SecretString>;

inline SecretAnswer answer_from(std::string_view value) {
    return platform::SecretString{value};
}

inline TelegramConfig husband_config() {
    TelegramConfig c;
    c.husband_user_id = kHusband;
    return c;
}

/* The media section with a transcriber named: hearing is on, under the documented caps (20 MiB, five minutes). The
   default MediaConfig — an empty endpoint — is the feature off, which is what every other fixture gets. */
inline aw::smlq_sfw::core::MediaConfig hearing_config() {
    aw::smlq_sfw::core::MediaConfig media;
    media.transcription.endpoint = "http://speech:8000";
    return media;
}

/* With telegram.receive_failure_limit set, for the receive loop's exception boundary. */
inline TelegramConfig receive_limit_config(int limit) {
    TelegramConfig c = husband_config();
    c.receive_failure_limit = limit;
    return c;
}

/* Holds start() inside the client factory until released, so a test can call stop() while start() is in flight. */
struct StartGate {
    std::mutex m;
    std::condition_variable cv;
    bool entered = false;
    bool open = false;

    /* Runs inside the td_client_fn, i.e. in the middle of start(). */
    void hold() {
        std::unique_lock lock(m);
        entered = true;
        cv.notify_all();
        cv.wait(lock, [this]() { return open; });
    }
    void wait_entered() {
        std::unique_lock lock(m);
        cv.wait(lock, [this]() { return entered; });
    }
    void release() {
        {
            std::scoped_lock lock(m);
            open = true;
        }
        cv.notify_all();
    }
};

} // namespace channel_tg_test

#endif // CHANNEL_TG_TESTS_FIXTURES_COMMON_HPP
