/** @file imedia.hpp ITranscriber::transcribe — the audio-to-text query, with the request and the transcript */

#ifndef CORE_MEDIA_IMEDIA_HPP
#define CORE_MEDIA_IMEDIA_HPP

/* The transcriber as a query on an injected interface, the same shape as ILLMClient: a handler asks for a spoken
   note's text and gets a Transcript or an Error, and never sees a socket, a URL, a multipart body or JSON. The HTTP
   adapter in infra/speech implements it against the configured speech service. */

#include "core/error.hpp"
#include "core/types.hpp"

#include <aw/tpl/threading/cancellation_token.hpp>
#include <aw/tpl/threading/tasks/task.hpp>

#include <expected>
#include <string>

namespace aw::smlq_sfw::core::media {

/* One audio file to turn into text. `bytes` is the file as Telegram delivered it — opaque here, and never logged;
   `mime` is the container's type, which the service needs to pick a decoder; `language` is the caller's hint when it
   has one, and empty means let the service detect it. */
struct AudioRequest {
    TraceId trace_id;
    std::string bytes;
    std::string mime;
    std::string language;
};

/* What was heard. `language` is the service's answer when it names one and empty when it does not — it is useful to
   the prompt only as provenance, so nothing depends on it arriving. */
struct Transcript {
    std::string text;
    std::string language;
};

class ITranscriber {
public:
    virtual ~ITranscriber() = default;
    /* One audio file's text. Transient transport failures are retried inside, at most once, under the adapter's
       deadline; the caller sees the final outcome. Throws OperationCanceledException when `cancel` fires before it is
       ready — a shutdown must not wait out a second 20-second attempt. */
    [[nodiscard]] virtual aw::tpl::threading::tasks::Task<std::expected<Transcript, Error>>
    transcribe(AudioRequest request, aw::tpl::threading::CancellationToken cancel) = 0;
};

} // namespace aw::smlq_sfw::core::media

#endif // CORE_MEDIA_IMEDIA_HPP
