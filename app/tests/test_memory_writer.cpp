/** @file test_memory_writer.cpp The app's MemoryWriter: both facts persist with their direction, a failure is left to
    the store, and start/stop are idempotent */

#include "core/events/channel.hpp"
#include "core/storage/memory_store.hpp"
#include "core/trace_id.hpp"
#include "wiring/memory_writer.hpp"

#include <aw/tpl/threading/tasks/task.hpp>
#include <aw/tobus/transports/in_process_bus.hpp>
#include <catch2/catch_test_macros.hpp>

#include <algorithm>
#include <chrono>
#include <cstddef>
#include <expected>
#include <memory>
#include <mutex>
#include <string>
#include <utility>
#include <vector>

namespace core = aw::smlq_sfw::core;
namespace app = aw::smlq_sfw::app::wiring;
namespace tasks = aw::tpl::threading::tasks;

namespace {

/* Records what the writer asked it to store; `fail` turns every save into the store's own failure. */
struct FakeStore final : core::IMemoryStore {
    std::mutex mu;
    std::vector<core::MemoryMessage> saved;
    int reads = 0;
    bool fail = false;

    [[nodiscard]] tasks::Task<std::expected<void, core::Error>> save(core::TraceId trace_id,
                                                                     core::MemoryMessage message) override {
        std::scoped_lock lock(mu);
        saved.push_back(std::move(message));
        if (fail) {
            co_return std::unexpected(core::Error{core::ErrorCode::storage_query_fail, "scripted", trace_id});
        }
        co_return std::expected<void, core::Error>{};
    }
    [[nodiscard]] tasks::Task<std::expected<std::vector<core::MemoryMessage>, core::Error>>
    recent(core::TraceId, core::ChatId, std::size_t) override {
        ++reads;
        co_return std::vector<core::MemoryMessage>{};
    }
    [[nodiscard]] tasks::Task<std::expected<std::size_t, core::Error>> remove_older_than(core::TraceId,
                                                                                         core::Timestamp) override {
        co_return std::size_t{0};
    }
};

core::Timestamp at(std::int64_t unix_seconds) {
    return core::Timestamp{std::chrono::seconds{unix_seconds}};
}

} // namespace

TEST_CASE("app: both conversation facts are stored with their direction and Telegram ids", "[app][memory]") {
    auto bus = std::make_shared<aw::tobus::InProcessBus>();
    auto store = std::make_shared<FakeStore>();
    app::MemoryWriter writer{bus, store};
    writer.start();
    writer.start(); /* idempotent */

    bus->publish(core::channel::MessageReceivedEvent{core::SequentialTraceIdSource::for_index(1),
                                                     core::channel::IncomingMessage{.chat_id = 7,
                                                                                    .message_id = 100,
                                                                                    .sender_user_id = 11,
                                                                                    .received_at = at(1765000000),
                                                                                    .text = "from the husband"}});
    bus->publish(core::channel::MessageSentEvent{core::SequentialTraceIdSource::for_index(2), 7, 101, 11,
                                                 at(1765000001), "the reply"});
    bus->drain().wait();
    writer.stop();
    writer.stop(); /* idempotent */

    std::scoped_lock lock(store->mu);
    REQUIRE(store->saved.size() == 2);
    /* The bus promises no order between two deliveries, so the assertions find by direction, not by slot. */
    const auto incoming =
        std::ranges::find(store->saved, core::MessageDirection::incoming, &core::MemoryMessage::direction);
    const auto outgoing =
        std::ranges::find(store->saved, core::MessageDirection::outgoing, &core::MemoryMessage::direction);
    REQUIRE(incoming != store->saved.end());
    REQUIRE(outgoing != store->saved.end());
    REQUIRE(incoming->message_id == 100);
    REQUIRE(incoming->text == "from the husband");
    REQUIRE(incoming->sender_user_id == 11);
    REQUIRE(incoming->created_at == at(1765000000));
    REQUIRE(incoming->source == "live");
    REQUIRE(outgoing->message_id == 101);
    REQUIRE(outgoing->text == "the reply");
    REQUIRE(outgoing->created_at == at(1765000001));
}

/* A store that refuses every write is the store's own Error line and metric: the writer neither retries nor lets
   the failure escape the delivery, which is what keeps a reply independent of persistence. */
TEST_CASE("app: a failed write is left to the store and does not stop the writer", "[app][memory][RULE-MEMORY-02]") {
    auto bus = std::make_shared<aw::tobus::InProcessBus>();
    auto store = std::make_shared<FakeStore>();
    store->fail = true;
    app::MemoryWriter writer{bus, store};
    writer.start();

    bus->publish(core::channel::MessageReceivedEvent{
        core::SequentialTraceIdSource::for_index(3),
        core::channel::IncomingMessage{
            .chat_id = 7, .message_id = 1, .sender_user_id = 11, .received_at = at(1), .text = {}}});
    bus->drain().wait();
    writer.stop();

    std::scoped_lock lock(store->mu);
    REQUIRE(store->saved.size() == 1);
}
