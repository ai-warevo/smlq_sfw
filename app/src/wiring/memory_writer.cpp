/** @file memory_writer.cpp The two subscriptions and their field mapping; the store owns the failure reporting, and
    the embedding follows the save */

#include "wiring/memory_writer.hpp"

#include "telemetry/logger.hpp"

#include <aw/tpl/threading/tasks/task.hpp>

#include <utility>

namespace tel = aw::smlq_sfw::telemetry;

namespace aw::smlq_sfw::app::wiring {
namespace {

/* The write order is the contract: the message is stored first, so a missing or mismatched embedding can only cost
   the recall of that message, never the message itself. One Warn and one counter per skip; no retry — the next
   message is a better use of the embedding server than a second attempt at this one. */
aw::tpl::threading::tasks::Task<void> remember(std::shared_ptr<core::IMemoryStore> store,
                                               std::shared_ptr<core::llm::ILLMClient> llm,
                                               std::shared_ptr<core::ITelemetry> telemetry, core::TraceId trace,
                                               core::MemoryMessage message) {
    const auto chat_id = message.chat_id;
    const auto message_id = message.message_id;
    const auto text = message.text;
    if (!co_await store->save(trace, std::move(message))) co_return;
    auto embedding = co_await llm->embed(core::llm::EmbeddingRequest{.trace_id = trace, .input = text});
    telemetry->embedding_request(embedding ? core::EmbeddingStatus::ok
                                           : core::embedding_status(embedding.error().code));
    if (!embedding) {
        tel::Warn("app: embedding skipped trace={} chat={} msg={} code={} — the message stays stored", trace, chat_id,
                  message_id, embedding.error().code_name());
        co_return;
    }
    (void)co_await store->save_embedding(trace, chat_id, message_id, embedding->model, std::move(embedding->vector));
}

} // namespace

MemoryWriter::MemoryWriter(std::shared_ptr<aw::tobus::IEventBus> bus, std::shared_ptr<core::IMemoryStore> store,
                           std::shared_ptr<core::llm::ILLMClient> llm, std::shared_ptr<core::ITelemetry> telemetry)
    : bus_(std::move(bus)),
      store_(std::move(store)),
      llm_(std::move(llm)),
      telemetry_(std::move(telemetry)) {}

void MemoryWriter::start() {
    if (incoming_) return;
    const auto store = store_;
    const auto llm = llm_;
    const auto telemetry = telemetry_;
    incoming_ = bus_->subscribe<core::channel::MessageReceivedEvent>(
        // NOLINTNEXTLINE(cppcoreguidelines-avoid-capturing-lambda-coroutines) — by value, and they outlive it
        [store, llm, telemetry](core::channel::MessageReceivedEvent evt) -> aw::tpl::threading::tasks::Task<void> {
            core::MemoryMessage message;
            message.chat_id = evt.message.chat_id;
            message.message_id = evt.message.message_id;
            message.sender_user_id = evt.message.sender_user_id;
            message.direction = core::MessageDirection::incoming;
            message.text = evt.message.text;
            message.created_at = evt.message.received_at;
            co_await remember(store, llm, telemetry, evt.trace_id, std::move(message));
            co_return;
        });
    outgoing_ = bus_->subscribe<core::channel::MessageSentEvent>(
        // NOLINTNEXTLINE(cppcoreguidelines-avoid-capturing-lambda-coroutines) — by value, and they outlive it
        [store, llm, telemetry](core::channel::MessageSentEvent evt) -> aw::tpl::threading::tasks::Task<void> {
            core::MemoryMessage message;
            message.chat_id = evt.chat_id;
            message.message_id = evt.message_id;
            message.sender_user_id = evt.sender_user_id;
            message.direction = core::MessageDirection::outgoing;
            message.text = std::move(evt.text);
            message.created_at = evt.sent_at;
            co_await remember(store, llm, telemetry, evt.trace_id, std::move(message));
            co_return;
        });
}

void MemoryWriter::stop() {
    if (incoming_) {
        incoming_->cancel();
        incoming_.reset();
    }
    if (outgoing_) {
        outgoing_->cancel();
        outgoing_.reset();
    }
}

} // namespace aw::smlq_sfw::app::wiring
