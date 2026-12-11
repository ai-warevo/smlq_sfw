/** @file turn_pipeline_seeing.cpp The image's words: Telegram's bytes through the channel's read side, then the
    describer's answer — two failures the turn answers with the same sentence, and nothing here retries */

#include "brain/turn_pipeline.hpp"

#include "telemetry/logger.hpp"

#include <chrono>
#include <cstddef>
#include <optional>
#include <string>
#include <string_view>
#include <utility>

namespace tel = aw::smlq_sfw::telemetry;

namespace aw::smlq_sfw::brain {

namespace {

/* The container the bytes are in, read from the bytes. The attachment carries no mime, and the kind cannot always
   name one: a still sticker's own file is WebP, while the thumbnail that stands for a moving sticker is a JPEG. These
   three arrive as one of those two formats and nothing else, so anything else is left unnamed and the describer sends
   the generic type the server reads the bytes behind. A JPEG opens with FF D8 FF; a WebP is a RIFF container whose
   form comes at byte eight. */
std::string_view mime_of(std::string_view bytes) {
    constexpr std::string_view kJpeg = "\xff\xd8\xff";
    constexpr std::string_view kRiff = "RIFF";
    constexpr std::string_view kWebp = "WEBP";
    constexpr std::size_t kFormAt = 8;
    if (bytes.starts_with(kJpeg)) return "image/jpeg";
    if (bytes.size() >= kFormAt + kWebp.size() && bytes.starts_with(kRiff) &&
        bytes.substr(kFormAt, kWebp.size()) == kWebp)
        return "image/webp";
    return {};
}

} // namespace

aw::tpl::threading::tasks::Task<std::optional<std::string>>
TurnPipeline::describe_image(core::TraceId trace, core::channel::Attachment attachment, core::ChatId chat_id,
                             core::MessageId message_id, aw::tpl::threading::CancellationToken cancel) {
    /* The same two failures the note has, and the same answer to him: he sent an image she could not see, and which
    half failed is an operator's business rather than his. A failed download is one Warn and nothing is asked of the
    describer. */
    auto bytes = co_await queries_->download_media(trace, attachment.file_id);
    if (!bytes) {
        tel::Warn("brain: image unavailable trace={} chat={} msg={} code={} — answering the fallback", trace, chat_id,
                  message_id, bytes.error().code_name());
        co_return std::nullopt;
    }
    const auto describe_started = now();
    /* Named before the bytes move into the request. */
    auto mime = std::string{mime_of(*bytes)};
    auto seen = co_await describer_->describe(
        core::media::ImageRequest{.trace_id = trace, .bytes = std::move(*bytes), .mime = std::move(mime), .prompt = {}},
        cancel);
    if (!seen) {
        tel::Warn("brain: description failed trace={} chat={} msg={} code={} — answering the fallback", trace, chat_id,
                  message_id, seen.error().code_name());
        co_return std::nullopt;
    }
    /* The trace, the image's own size and the call's — never the text and never the bytes: a description is what he
    sent, and a log is not the place it is repeated. */
    tel::Debug("brain: image described trace={} chat={} msg={} size_bytes={} elapsed_ms={}", trace, chat_id, message_id,
               attachment.size_bytes,
               std::chrono::duration_cast<std::chrono::milliseconds>(now() - describe_started).count());
    co_return seen->text;
}

} // namespace aw::smlq_sfw::brain
