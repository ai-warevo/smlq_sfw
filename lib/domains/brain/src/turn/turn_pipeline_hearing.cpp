/** @file turn_pipeline_hearing.cpp The note's words: Telegram's bytes through the channel's read side, then the
    transcriber's answer — two failures the turn answers with the same sentence, and nothing here retries; and that
    sentence itself, which the image the describer could not read is answered with too */

#include "brain/turn_pipeline.hpp"

#include "telemetry/logger.hpp"

#include <chrono>
#include <optional>
#include <string>
#include <utility>

namespace tel = aw::smlq_sfw::telemetry;

namespace aw::smlq_sfw::brain {

void TurnPipeline::answer_media_fallback(core::TraceId trace, core::ChatId chat_id, core::MessageId message_id,
                                         const aw::tpl::threading::CancellationToken& cancel,
                                         std::chrono::steady_clock::time_point started) const {
    core::channel::SendMessageCommand cmd;
    cmd.trace_id = trace;
    cmd.message.chat_id = chat_id;
    cmd.message.reply_to_message_id = message_id;
    /* The same rule the generated reply follows: what is published is the rendered text. */
    cmd.message.text = style_.render(kMediaFallbackReply);
    /* The transcription or the description may have returned just as a stop landed: never publish once shutdown
    began. */
    if (cancel.is_cancellation_requested()) return;
    bus_->publish(cmd);
    telemetry_->observe_processing(now() - started);
}

aw::tpl::threading::tasks::Task<std::optional<std::string>>
TurnPipeline::transcribe_note(core::TraceId trace, core::channel::Attachment attachment, core::ChatId chat_id,
                              core::MessageId message_id, aw::tpl::threading::CancellationToken cancel) {
    /* Telegram's handle names the file, never a path: the bytes are opaque here, and the transcriber is the one thing
       that reads them. A failed download is one Warn and the same sentence a failed transcription gets — he sent a
       note she could not hear, and which half failed is an operator's business rather than his. */
    auto bytes = co_await queries_->download_media(trace, attachment.file_id);
    if (!bytes) {
        tel::Warn("brain: note unavailable trace={} chat={} msg={} code={} — answering the fallback", trace, chat_id,
                  message_id, bytes.error().code_name());
        co_return std::nullopt;
    }
    /* The container the one medium this build accepts always has: Telegram sends a voice note as OGG/Opus, and the
       channel's attachment carries no mime to name it, so the caller that knows the kind is the one that names it. The
       language is left to the service, which detects it. */
    const auto transcribe_started = now();
    auto heard = co_await transcriber_->transcribe(
        core::media::AudioRequest{.trace_id = trace, .bytes = std::move(*bytes), .mime = "audio/ogg", .language = {}},
        cancel);
    if (!heard) {
        tel::Warn("brain: transcription failed trace={} chat={} msg={} code={} — answering the fallback", trace,
                  chat_id, message_id, heard.error().code_name());
        co_return std::nullopt;
    }
    /* The trace, the note's own length and the call's — never the text and never the bytes: a transcript is what he
       said, and a log is not the place it is repeated. */
    tel::Debug("brain: note transcribed trace={} chat={} msg={} duration_s={} elapsed_ms={}", trace, chat_id,
               message_id, attachment.duration_seconds,
               std::chrono::duration_cast<std::chrono::milliseconds>(now() - transcribe_started).count());
    co_return heard->text;
}

} // namespace aw::smlq_sfw::brain
