/** @file tg_channel_queries.cpp TgChannel's read side: a query's request goes out under its slot, and what the
    receive thread hears for that slot is handed to the coroutine waiting in it */

#include "channel/tg_channel_impl.hpp"

#include <cstdint>
#include <utility>

namespace aw::smlq_sfw::channel_tg {

using aw::smlq_sfw::core::ChatId;
using aw::smlq_sfw::core::TraceId;

bool TgChannel::send_query(RequestKind kind, const TraceId& trace_id, ChatId chat_id, std::uint64_t slot,
                           td_api::object_ptr<td_api::Function> request) {
    /* A refusal is the query's to report — its coroutine logs the one line — so nothing is logged here, and a channel
       that is closing/stopped answers channel_query_fail instead of reaching TDLib. */
    if (closing_) return false;
    return register_and_send(kind, trace_id, chat_id, slot, std::move(request));
}

void TgChannel::settle_query(std::uint64_t slot, td_api::object_ptr<td_api::Object> result) {
    /* The answer leaves the channel here: a query's reply is the caller's, never the channel's state — which is why
       the receive thread hands it over instead of applying it. */
    if (queries_) queries_->settle(slot, PendingQueries::Answer{std::move(result)});
}

void TgChannel::reject_query(std::uint64_t slot, std::int32_t tdlib_code) {
    if (queries_) queries_->reject(slot, tdlib_code);
}

} // namespace aw::smlq_sfw::channel_tg
