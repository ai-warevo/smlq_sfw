/** @file tg_channel_media.cpp TgChannel's view of what a message carries beyond text: the one attachment the filter
    and the published event share, read off TDLib's content kinds — a voice note, a photo, a sticker, a video note */

#include "channel/tg_channel_impl.hpp"

namespace aw::smlq_sfw::channel_tg {

namespace {

namespace media = aw::smlq_sfw::core::channel;

/* Telegram's file as every attachment carries it: the handle a download is asked by, the stable id that outlives a
   session, and TDLib's own size when it knows it, its estimate when it does not — the cap is checked against the best
   number the message carries, and the read bounds the bytes a second time. */
media::Attachment attachment_of(media::MediaKind kind, const td_api::file& file) {
    media::Attachment attachment;
    attachment.kind = kind;
    attachment.file_id = file.id_;
    if (file.remote_) attachment.unique_id = file.remote_->unique_id_;
    const auto size = file.size_ != 0 ? file.size_ : file.expected_size_;
    attachment.size_bytes = size > 0 ? static_cast<std::uint64_t>(size) : 0U;
    return attachment;
}

/* The largest of a photo's sizes that carries a file: a photo arrives as several, and the one to describe is the most
   Telegram will hand over inside the cap, whichever order the sizes came in. */
const td_api::file* largest_photo_file(const td_api::photo& photo) {
    const td_api::file* largest = nullptr;
    std::int64_t largest_area = 0;
    for (const auto& size : photo.sizes_) {
        if (!size || !size->photo_ || size->width_ <= 0 || size->height_ <= 0) continue;
        const auto area = std::int64_t{size->width_} * size->height_;
        if (area > largest_area) {
            largest = size->photo_.get();
            largest_area = area;
        }
    }
    return largest;
}

} // namespace

std::optional<media::Attachment> TgChannel::media_of(const td_api::message& msg) {
    if (!msg.content_) return std::nullopt;
    switch (msg.content_->get_id()) {
    case td_api::messageVoiceNote::ID: {
        // NOLINTNEXTLINE(cppcoreguidelines-pro-type-static-cast-downcast) — TDLib has no RTTI; the id was just checked
        const auto& content = static_cast<const td_api::messageVoiceNote&>(*msg.content_);
        if (!content.voice_note_ || !content.voice_note_->voice_) return std::nullopt;
        auto attachment = attachment_of(media::MediaKind::voice, *content.voice_note_->voice_);
        attachment.duration_seconds = content.voice_note_->duration_;
        return attachment;
    }
    case td_api::messagePhoto::ID: {
        // NOLINTNEXTLINE(cppcoreguidelines-pro-type-static-cast-downcast) — TDLib has no RTTI; the id was just checked
        const auto& content = static_cast<const td_api::messagePhoto&>(*msg.content_);
        /* A photo with no size that carries a file has nothing a download could ask for: the message is dropped as
           non-text, like a service message, rather than published with a handle of 0. */
        if (!content.photo_) return std::nullopt;
        const auto* file = largest_photo_file(*content.photo_);
        if (file == nullptr) return std::nullopt;
        return attachment_of(media::MediaKind::photo, *file);
    }
    case td_api::messageSticker::ID: {
        // NOLINTNEXTLINE(cppcoreguidelines-pro-type-static-cast-downcast) — TDLib has no RTTI; the id was just checked
        const auto& content = static_cast<const td_api::messageSticker&>(*msg.content_);
        if (!content.sticker_) return std::nullopt;
        const auto& sticker = *content.sticker_;
        /* A still sticker is an image. An animated or a video one is a Lottie or a WebM file, which no vision model
           reads, so the sticker travels by the still Telegram made of it — the video note's rule, below. */
        const bool still = sticker.format_ && sticker.format_->get_id() == td_api::stickerFormatWebp::ID;
        const td_api::file* file = nullptr;
        if (still) {
            file = sticker.sticker_.get();
        } else if (sticker.thumbnail_) {
            file = sticker.thumbnail_->file_.get();
        }
        if (file == nullptr) return std::nullopt;
        return attachment_of(media::MediaKind::sticker, *file);
    }
    case td_api::messageVideoNote::ID: {
        /* ponytail: one thumbnail stands for a moving image — frame extraction through a media dependency */
        // NOLINTNEXTLINE(cppcoreguidelines-pro-type-static-cast-downcast) — TDLib has no RTTI; the id was just checked
        const auto& content = static_cast<const td_api::messageVideoNote&>(*msg.content_);
        if (!content.video_note_ || !content.video_note_->thumbnail_) return std::nullopt;
        const auto& file = content.video_note_->thumbnail_->file_;
        if (!file) return std::nullopt;
        return attachment_of(media::MediaKind::video_note, *file);
    }
    case td_api::messageVideo::ID:
    case td_api::messageDocument::ID: {
        /* Named by core and read by no phase: carried by its kind alone, so the filter counts it by what it is before
           it drops the message as non-text. */
        media::Attachment attachment;
        attachment.kind =
            msg.content_->get_id() == td_api::messageVideo::ID ? media::MediaKind::video : media::MediaKind::document;
        return attachment;
    }
    default:
        /* A kind core has no name for, or a service message: the filter drops it as non-text without counting it, and
           the phase that reads it adds its kind to core. */
        return std::nullopt;
    }
}

} // namespace aw::smlq_sfw::channel_tg
