/** @file speech_transcriber.hpp SpeechTranscriber — the OpenAI-compatible /v1/audio/transcriptions client */

#ifndef INFRA_SPEECH_SPEECH_TRANSCRIBER_HPP
#define INFRA_SPEECH_SPEECH_TRANSCRIBER_HPP

/* The speech service behind core::media::ITranscriber: a multipart POST of the note's bytes to
   `<media.transcription.endpoint>/v1/audio/transcriptions`, one trailing retry for a transient failure, and a cache
   keyed by the audio's digest. It owns the HTTP transport handle and the thread it runs on; the composition root is
   the only place that names it. */

#include "core/media/imedia.hpp"
#include "core/telemetry/itelemetry.hpp"
#include "http/http_transport.hpp"
#include "http/http_worker.hpp"

#include <aw/tpl/threading/cancellation_token.hpp>
#include <aw/tpl/threading/tasks/task.hpp>

#include <chrono>
#include <cstddef>
#include <expected>
#include <functional>
#include <memory>
#include <string>

namespace aw::smlq_sfw::infra::speech {

struct SpeechTranscriberOptions {
    std::string endpoint; /* base URL, no trailing slash: "http://speech:8000" */
    std::string model;    /* the model the service transcribes with, sent as the `model` part */
    std::chrono::milliseconds connect_timeout{2000};
    /* A five-minute note is a few hundred kilobytes and a whisper-class service answers it well inside twenty seconds;
       past that the reply is late whether or not it would have been right (docs/ARCHITECTURE.md § Event Flow). */
    std::chrono::milliseconds total_timeout{20000};
    /* The one retry waits this long. A note is on the reply's critical path, so the wait is short. */
    std::chrono::milliseconds retry_delay{250};
};

/* src/transcript_cache.hpp's store, named here because a member holds it: the caller never sees the type, and a
   shared_ptr needs no complete definition in this header. */
class TranscriptCache;

class SpeechTranscriber final : public core::media::ITranscriber {
public:
    /* `transport` is used from the worker's thread only. One worker thread is the whole concurrency: Brain answers one
       message at a time (`RULE-BRAIN-01`), so a second note is one the lane is not asking for yet. `clock` times the
       latency histogram — the composition root passes the steady clock, a test its own. */
    SpeechTranscriber(std::shared_ptr<http::IHttpTransport> transport, SpeechTranscriberOptions options,
                      std::shared_ptr<core::ITelemetry> telemetry,
                      std::function<std::chrono::steady_clock::time_point()> clock);

    [[nodiscard]] aw::tpl::threading::tasks::Task<std::expected<core::media::Transcript, core::Error>>
    transcribe(core::media::AudioRequest request, aw::tpl::threading::CancellationToken cancel) override;

private:
    /* The attempts the note gets: the first, and at most one retry. */
    static constexpr std::size_t kAttempts = 2;

    std::shared_ptr<http::IHttpTransport> transport_;
    SpeechTranscriberOptions options_;
    std::shared_ptr<core::ITelemetry> telemetry_;
    std::function<std::chrono::steady_clock::time_point()> clock_;
    /* The digest-keyed transcript store: bounded, and separate from any other cache in the build. Declared before the
       worker so the worker's threads are joined before it goes away. */
    std::shared_ptr<TranscriptCache> cache_;
    http::HttpWorker worker_;
};

} // namespace aw::smlq_sfw::infra::speech

#endif // INFRA_SPEECH_SPEECH_TRANSCRIBER_HPP
