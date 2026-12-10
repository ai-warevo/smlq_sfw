/** @file channel_queries.hpp The channel's read side as a case scripts it, with every call recorded */

/* Hand-written guard: llvm-header-guard only derives guards from include/ paths, which a test header does not have. */
#ifndef TOOLS_TESTS_FAKES_CHANNEL_QUERIES_HPP
#define TOOLS_TESTS_FAKES_CHANNEL_QUERIES_HPP

/* What a tool may see of Telegram, faked: each query answers what the case set — or the one failure it set — and
   records the chat and the argument it was asked with, which is how a case pins the chat scope the seam promises. */

#include "core/channel/queries.hpp"
#include "core/types.hpp"

#include <aw/tpl/threading/tasks/task.hpp>

#include <chrono>
#include <cstddef>
#include <expected>
#include <optional>
#include <string>
#include <utility>
#include <vector>

namespace tools_test {

namespace channel = aw::smlq_sfw::core::channel;
namespace tasks = aw::tpl::threading::tasks;

struct FakeQueries final : channel::IChannelQueries {
    /* The answers, per query; `failure` answers instead of them when it is set. */
    std::vector<channel::ChatInfo> chats;
    std::vector<channel::HistoryMessage> messages;
    channel::AvailableReactions reactions;
    std::optional<aw::smlq_sfw::core::Error> failure;

    /* What the tools asked, in order. */
    std::size_t list_calls = 0;
    std::vector<aw::smlq_sfw::core::ChatId> history_chats;
    std::vector<aw::smlq_sfw::core::MessageId> history_anchors;
    std::vector<aw::smlq_sfw::core::ChatId> message_chats;
    std::vector<std::string> message_queries;
    std::vector<std::string> chat_queries;
    std::vector<aw::smlq_sfw::core::ChatId> reaction_chats;

    [[nodiscard]] tasks::Task<std::expected<std::vector<channel::ChatInfo>, aw::smlq_sfw::core::Error>>
    list_chats(aw::smlq_sfw::core::TraceId) override {
        ++list_calls;
        if (failure) co_return std::unexpected(*failure);
        co_return chats;
    }

    [[nodiscard]] tasks::Task<std::expected<std::vector<channel::HistoryMessage>, aw::smlq_sfw::core::Error>>
    history_around(aw::smlq_sfw::core::TraceId, aw::smlq_sfw::core::ChatId chat_id,
                   aw::smlq_sfw::core::MessageId around_message_id) override {
        history_chats.push_back(chat_id);
        history_anchors.push_back(around_message_id);
        if (failure) co_return std::unexpected(*failure);
        co_return messages;
    }

    [[nodiscard]] tasks::Task<std::expected<std::vector<channel::HistoryMessage>, aw::smlq_sfw::core::Error>>
    search_messages(aw::smlq_sfw::core::TraceId, aw::smlq_sfw::core::ChatId chat_id, std::string query) override {
        message_chats.push_back(chat_id);
        message_queries.push_back(std::move(query));
        if (failure) co_return std::unexpected(*failure);
        co_return messages;
    }

    [[nodiscard]] tasks::Task<std::expected<std::vector<channel::ChatInfo>, aw::smlq_sfw::core::Error>>
    search_chats(aw::smlq_sfw::core::TraceId, std::string query) override {
        chat_queries.push_back(std::move(query));
        if (failure) co_return std::unexpected(*failure);
        co_return chats;
    }

    [[nodiscard]] tasks::Task<std::expected<channel::AvailableReactions, aw::smlq_sfw::core::Error>>
    available_reactions(aw::smlq_sfw::core::TraceId, aw::smlq_sfw::core::ChatId chat_id) override {
        reaction_chats.push_back(chat_id);
        if (failure) co_return std::unexpected(*failure);
        co_return reactions;
    }

    /* No tool of the v1 set downloads anything: the speech phase is the first caller, and it adds its case here. */
    [[nodiscard]] tasks::Task<std::expected<std::string, aw::smlq_sfw::core::Error>>
    download_media(aw::smlq_sfw::core::TraceId, aw::smlq_sfw::core::FileId) override {
        co_return std::unexpected(
            aw::smlq_sfw::core::Error{aw::smlq_sfw::core::ErrorCode::channel_query_fail, "the fake has no media"});
    }
};

/* One chat and one message, the shapes the answers carry: two cases share them rather than restating every field. */
inline channel::ChatInfo chat(aw::smlq_sfw::core::ChatId id, std::string title, channel::ChatKind kind,
                              std::uint32_t unread) {
    channel::ChatInfo info;
    info.chat_id = id;
    info.title = std::move(title);
    info.kind = kind;
    info.unread_count = unread;
    return info;
}

inline channel::HistoryMessage message(aw::smlq_sfw::core::MessageId id, aw::smlq_sfw::core::UserId sender,
                                       std::string text) {
    channel::HistoryMessage out;
    out.message_id = id;
    out.sender_user_id = sender;
    out.sent_at = channel::Timestamp{std::chrono::seconds{1'700'000'000}};
    out.is_outgoing = false;
    out.text = std::move(text);
    return out;
}

} // namespace tools_test

#endif // TOOLS_TESTS_FAKES_CHANNEL_QUERIES_HPP
