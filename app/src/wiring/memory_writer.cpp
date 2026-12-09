/** @file memory_writer.cpp The two subscriptions and their field mapping; the store owns the failure reporting */

#include "wiring/memory_writer.hpp"

#include <aw/tpl/threading/tasks/task.hpp>

#include <utility>

namespace aw::smlq_sfw::app::wiring {

MemoryWriter::MemoryWriter(std::shared_ptr<aw::tobus::IEventBus> bus, std::shared_ptr<core::IMemoryStore> store)
    : bus_(std::move(bus)),
      store_(std::move(store)) {}

MemoryWriter::~MemoryWriter() {
    stop();
}

void MemoryWriter::start() {
    if (incoming_) return;
    const auto store = store_;
    incoming_ = bus_->subscribe<core::channel::MessageReceivedEvent>(
        // NOLINTNEXTLINE(cppcoreguidelines-avoid-capturing-lambda-coroutines) — never suspends
        [store](core::channel::MessageReceivedEvent evt) -> aw::tpl::threading::tasks::Task<void> {
            core::MemoryMessage message;
            message.chat_id = evt.message.chat_id;
            message.message_id = evt.message.message_id;
            message.sender_user_id = evt.message.sender_user_id;
            message.direction = core::MessageDirection::incoming;
            message.text = evt.message.text;
            message.created_at = evt.message.received_at;
            (void)co_await store->save(evt.trace_id, std::move(message));
            co_return;
        });
    outgoing_ = bus_->subscribe<core::channel::MessageSentEvent>(
        // NOLINTNEXTLINE(cppcoreguidelines-avoid-capturing-lambda-coroutines) — never suspends
        [store](core::channel::MessageSentEvent evt) -> aw::tpl::threading::tasks::Task<void> {
            core::MemoryMessage message;
            message.chat_id = evt.chat_id;
            message.message_id = evt.message_id;
            message.sender_user_id = evt.sender_user_id;
            message.direction = core::MessageDirection::outgoing;
            message.text = std::move(evt.text);
            message.created_at = evt.sent_at;
            (void)co_await store->save(evt.trace_id, std::move(message));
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
