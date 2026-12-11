/** @file imedia.hpp ITranscriber::transcribe and IImageDescriber::describe — the audio-to-text and the image-to-text
    queries, with their requests and answers */

#ifndef CORE_MEDIA_IMEDIA_HPP
#define CORE_MEDIA_IMEDIA_HPP

/* The transcriber and the describer as queries on injected interfaces, the same shape as ILLMClient: a handler asks
   for a spoken note's text or an image's description and gets a Transcript, an ImageDescription or an Error, and never
   sees a socket, a URL, a multipart body, a data URI or JSON. The HTTP adapter in infra/speech implements the first
   against the configured speech service; the one in infra/llm implements the second against the reply server's vision
   projector. */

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

/* One image to turn into a description: a photo, a sticker, or the thumbnail that stands for a video note. `bytes`
   is the file as Telegram delivered it — opaque here, and never logged; `mime` is the type the model server is told
   the bytes are; `prompt` is the describer's instruction, which the adapter bounds and which is part of the cache
   identity, so a changed prompt is a new description. */
struct ImageRequest {
    TraceId trace_id;
    std::string bytes;
    std::string mime;
    std::string prompt;
};

/* What the image shows, in the model's words and bounded by `media.description_max_chars`. Nothing else: the model's
   reasoning, the request and the bytes stay behind the adapter. */
struct ImageDescription {
    std::string text;
};

class IImageDescriber {
public:
    virtual ~IImageDescriber() = default;
    /* One image's description. Transient transport failures are retried inside, at most once, under the adapter's
       deadline; the caller sees the final outcome. Throws OperationCanceledException when `cancel` fires before it is
       ready. An empty `bytes` is refused before any request (`media_unsupported`). */
    [[nodiscard]] virtual aw::tpl::threading::tasks::Task<std::expected<ImageDescription, Error>>
    describe(ImageRequest request, aw::tpl::threading::CancellationToken cancel) = 0;
};

} // namespace aw::smlq_sfw::core::media

#endif // CORE_MEDIA_IMEDIA_HPP
