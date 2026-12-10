/** @file test_memory_writer.cpp The app's MemoryWriter: both facts persist with their direction and their embedding,
    a failure is left to the store, start/stop are idempotent, and the embedding half it shares with History import
    attaches to a row someone else stored */

#include "core/events/channel.hpp"
#include "core/llm/illm_client.hpp"
#include "core/storage/memory_store.hpp"
#include "core/telemetry/itelemetry.hpp"
#include "core/trace_id.hpp"
#include "wiring/memory_writer.hpp"

#include <aw/tpl/threading/tasks/task.hpp>
#include <aw/tobus/transports/in_process_bus.hpp>
#include <catch2/catch_test_macros.hpp>

#include <algorithm>
#include <atomic>
#include <chrono>
#include <cstddef>
#include <expected>
#include <memory>
#include <mutex>
#include <optional>
#include <string>
#include <utility>
#include <vector>

namespace core = aw::smlq_sfw::core;
namespace app = aw::smlq_sfw::app::wiring;
namespace tasks = aw::tpl::threading::tasks;

namespace {

/* Records what the writer asked it to store; `fail` turns every save into the store's own failure. The call order is
   the contract the writer promises: the message is stored before its embedding is attached. */
struct FakeStore final : core::IMemoryStore {
    std::mutex mu;
    std::vector<core::MemoryMessage> saved;
    std::vector<core::MessageId> embedding_ids;
    std::vector<std::string> embedding_models;
    std::vector<std::vector<float>> embedding_vectors;
    std::vector<std::string> order;
    int reads = 0;
    bool fail = false;

    [[nodiscard]] tasks::Task<std::expected<void, core::Error>> save(core::TraceId trace_id,
                                                                     core::MemoryMessage message) override {
        std::scoped_lock lock(mu);
        order.emplace_back("save");
        saved.push_back(std::move(message));
        if (fail) {
            co_return std::unexpected(core::Error{core::ErrorCode::storage_query_fail, "scripted", trace_id});
        }
        co_return std::expected<void, core::Error>{};
    }
    [[nodiscard]] tasks::Task<std::expected<void, core::Error>> save_embedding(core::TraceId, core::ChatId,
                                                                               core::MessageId message_id,
                                                                               std::string model,
                                                                               std::vector<float> vector) override {
        std::scoped_lock lock(mu);
        order.emplace_back("embedding");
        embedding_ids.push_back(message_id);
        embedding_models.push_back(std::move(model));
        embedding_vectors.push_back(std::move(vector));
        co_return std::expected<void, core::Error>{};
    }
    [[nodiscard]] tasks::Task<std::expected<std::vector<core::MemoryMessage>, core::Error>>
    recent(core::TraceId, core::ChatId, std::size_t) override {
        ++reads;
        co_return std::vector<core::MemoryMessage>{};
    }
    [[nodiscard]] tasks::Task<std::expected<std::vector<core::SearchHit>, core::Error>>
    similar_messages(core::TraceId, core::ChatId, std::string, std::vector<float>, std::size_t) override {
        co_return std::vector<core::SearchHit>{};
    }
    [[nodiscard]] tasks::Task<std::expected<std::size_t, core::Error>> remove_older_than(core::TraceId,
                                                                                         core::Timestamp) override {
        co_return std::size_t{0};
    }
    [[nodiscard]] tasks::Task<std::expected<void, core::Error>> upsert_fact(core::TraceId, core::UserFact) override {
        co_return std::expected<void, core::Error>{};
    }
    [[nodiscard]] tasks::Task<std::expected<std::vector<core::UserFact>, core::Error>>
    facts_for(core::TraceId, core::ChatId, double, std::size_t) override {
        co_return std::vector<core::UserFact>{};
    }
    /* Personality arrives with its own phase: the profile is not what this case scripts, so the surface answers the
       empty store and a save that stores nothing. */
    [[nodiscard]] aw::tpl::threading::tasks::Task<std::expected<std::optional<core::PersonalityProfile>, core::Error>>
    current_personality(core::TraceId) override {
        co_return std::optional<core::PersonalityProfile>{};
    }
    [[nodiscard]] aw::tpl::threading::tasks::Task<std::expected<void, core::Error>>
    save_personality_profile(core::TraceId, core::ProfileVersion, std::vector<core::StyleExample>) override {
        co_return std::expected<void, core::Error>{};
    }
    [[nodiscard]] aw::tpl::threading::tasks::Task<std::expected<std::optional<core::MoodRecord>, core::Error>>
    mood_state(core::TraceId, core::ChatId) override {
        co_return std::optional<core::MoodRecord>{};
    }
    [[nodiscard]] aw::tpl::threading::tasks::Task<std::expected<void, core::Error>>
    save_mood_state(core::TraceId, core::MoodRecord) override {
        co_return std::expected<void, core::Error>{};
    }
};

/* The model as far as the writer sees it: one vector, or a scripted failure. */
struct FakeLlm final : core::llm::ILLMClient {
    std::mutex mu;
    std::vector<std::string> embedded;
    std::atomic<int> embed_calls{0};
    std::optional<core::ErrorCode> fail_with;

    aw::tpl::threading::tasks::Task<std::expected<core::llm::GenerateResponse, core::Error>>
    generate(core::llm::GenerateRequest request, aw::tpl::threading::CancellationToken) override {
        co_return std::unexpected(core::Error{core::ErrorCode::llm_unavailable, "unused", request.trace_id});
    }
    aw::tpl::threading::tasks::Task<std::expected<core::llm::EmbeddingResponse, core::Error>>
    embed(core::llm::EmbeddingRequest request) override {
        ++embed_calls;
        std::scoped_lock lock(mu);
        embedded.push_back(request.input);
        if (fail_with) {
            co_return std::unexpected(core::Error{*fail_with, "scripted", request.trace_id});
        }
        co_return core::llm::EmbeddingResponse{.model = "nomic-embed-test", .vector = {1.0F, 0.0F}};
    }
};

/* The embedding counter the writer reports: one per call, with the bounded label. */
struct RecordingTelemetry final : core::ITelemetry {
    std::atomic<int> ok{0};
    std::atomic<int> error{0};
    std::atomic<int> mismatch{0};

    void embedding_request(core::EmbeddingStatus status) override {
        switch (status) {
        case core::EmbeddingStatus::ok:
            ++ok;
            break;
        case core::EmbeddingStatus::dimension_mismatch:
            ++mismatch;
            break;
        case core::EmbeddingStatus::error:
            ++error;
            break;
        }
    }
};

core::Timestamp at(std::int64_t unix_seconds) {
    return core::Timestamp{std::chrono::seconds{unix_seconds}};
}

} // namespace

TEST_CASE("app: both conversation facts are stored with their direction and Telegram ids", "[app][memory]") {
    auto bus = std::make_shared<aw::tobus::InProcessBus>();
    auto store = std::make_shared<FakeStore>();
    auto llm = std::make_shared<FakeLlm>();
    auto telemetry = std::make_shared<RecordingTelemetry>();
    app::MemoryWriter writer{bus, store, llm, telemetry};
    writer.start();
    writer.start(); /* idempotent */

    bus->publish(core::channel::MessageReceivedEvent{core::SequentialTraceIdSource::for_index(1),
                                                     core::channel::IncomingMessage{.chat_id = 7,
                                                                                    .message_id = 100,
                                                                                    .sender_user_id = 11,
                                                                                    .received_at = at(1765000000),
                                                                                    .text = "from the husband",
                                                                                    .attachment = std::nullopt}});
    bus->drain().wait();
    writer.stop();
    writer.stop(); /* idempotent */

    std::scoped_lock lock(store->mu);
    REQUIRE(store->saved.size() == 1);
    REQUIRE(store->saved.front().message_id == 100);
    REQUIRE(store->saved.front().text == "from the husband");
    REQUIRE(store->saved.front().sender_user_id == 11);
    REQUIRE(store->saved.front().direction == core::MessageDirection::incoming);
    REQUIRE(store->saved.front().created_at == at(1765000000));
    REQUIRE(store->saved.front().source == "live");
}

/* A reply's id and direction come from the sent fact, and its embedding follows its save like every other message. */
TEST_CASE("app: a delivered reply is stored as out and embedded after its save", "[app][memory][RULE-MEMORY-01]") {
    auto bus = std::make_shared<aw::tobus::InProcessBus>();
    auto store = std::make_shared<FakeStore>();
    auto llm = std::make_shared<FakeLlm>();
    auto telemetry = std::make_shared<RecordingTelemetry>();
    app::MemoryWriter writer{bus, store, llm, telemetry};
    writer.start();

    bus->publish(core::channel::MessageSentEvent{core::SequentialTraceIdSource::for_index(2), 7, 101, 11,
                                                 at(1765000001), "the reply"});
    bus->drain().wait();
    writer.stop();

    std::scoped_lock lock(store->mu);
    REQUIRE(store->saved.size() == 1);
    REQUIRE(store->saved.front().message_id == 101);
    REQUIRE(store->saved.front().direction == core::MessageDirection::outgoing);
    REQUIRE(store->saved.front().text == "the reply");
    REQUIRE(store->order == std::vector<std::string>{"save", "embedding"});
    REQUIRE(store->embedding_ids == std::vector<core::MessageId>{101});
    REQUIRE(store->embedding_models == std::vector<std::string>{"nomic-embed-test"});
    REQUIRE(store->embedding_vectors == std::vector<std::vector<float>>{{1.0F, 0.0F}});
    std::scoped_lock llm_lock(llm->mu);
    REQUIRE(llm->embedded == std::vector<std::string>{"the reply"});
    REQUIRE(telemetry->ok.load() == 1);
}

/* A store that refuses every write is the store's own Error line and metric: the writer neither retries nor lets
   the failure escape the delivery, which is what keeps a reply independent of persistence. */
TEST_CASE("app: a failed write is left to the store and does not stop the writer", "[app][memory][RULE-MEMORY-02]") {
    auto bus = std::make_shared<aw::tobus::InProcessBus>();
    auto store = std::make_shared<FakeStore>();
    auto llm = std::make_shared<FakeLlm>();
    auto telemetry = std::make_shared<RecordingTelemetry>();
    store->fail = true;
    app::MemoryWriter writer{bus, store, llm, telemetry};
    writer.start();

    bus->publish(core::channel::MessageReceivedEvent{core::SequentialTraceIdSource::for_index(3),
                                                     core::channel::IncomingMessage{.chat_id = 7,
                                                                                    .message_id = 1,
                                                                                    .sender_user_id = 11,
                                                                                    .received_at = at(1),
                                                                                    .text = {},
                                                                                    .attachment = std::nullopt}});
    bus->drain().wait();
    writer.stop();

    std::scoped_lock lock(store->mu);
    REQUIRE(store->saved.size() == 1);
    /* No save, no embedding: the vector would have nothing to hang off. */
    REQUIRE(store->embedding_ids.empty());
    REQUIRE(llm->embed_calls.load() == 0);
}

/* An embedding failure is one Warn and one counter; the message that caused it is already stored, and the next
   message is still embedded. The label separates the one failure an operator fixes in config. */
TEST_CASE("app: a failed embedding never loses the stored message", "[app][memory][RULE-MEMORY-05]") {
    auto bus = std::make_shared<aw::tobus::InProcessBus>();
    auto store = std::make_shared<FakeStore>();
    auto llm = std::make_shared<FakeLlm>();
    auto telemetry = std::make_shared<RecordingTelemetry>();
    llm->fail_with = core::ErrorCode::embedding_dimension_mismatch;
    app::MemoryWriter writer{bus, store, llm, telemetry};
    writer.start();

    bus->publish(core::channel::MessageReceivedEvent{core::SequentialTraceIdSource::for_index(4),
                                                     core::channel::IncomingMessage{.chat_id = 7,
                                                                                    .message_id = 2,
                                                                                    .sender_user_id = 11,
                                                                                    .received_at = at(2),
                                                                                    .text = "first",
                                                                                    .attachment = std::nullopt}});
    bus->drain().wait();

    {
        std::scoped_lock lock(store->mu);
        REQUIRE(store->saved.size() == 1);
        REQUIRE(store->embedding_ids.empty());
    }
    REQUIRE(telemetry->mismatch.load() == 1);

    llm->fail_with.reset();
    bus->publish(core::channel::MessageReceivedEvent{core::SequentialTraceIdSource::for_index(5),
                                                     core::channel::IncomingMessage{.chat_id = 7,
                                                                                    .message_id = 3,
                                                                                    .sender_user_id = 11,
                                                                                    .received_at = at(3),
                                                                                    .text = "second",
                                                                                    .attachment = std::nullopt}});
    bus->drain().wait();
    writer.stop();

    std::scoped_lock lock(store->mu);
    REQUIRE(store->saved.size() == 2);
    REQUIRE(store->embedding_ids == std::vector<core::MessageId>{3});
    REQUIRE(telemetry->ok.load() == 1);
}

/* The hoisted embedding half, as History import binds it: the vector hangs off the row the caller already stored, and
   a failed embed is the returned error — one Warn at the caller — with no second write. */
TEST_CASE("app: the embedding hook attaches a stored message's vector", "[app][memory]") {
    auto store = std::make_shared<FakeStore>();
    auto llm = std::make_shared<FakeLlm>();
    auto telemetry = std::make_shared<RecordingTelemetry>();
    const auto hook = app::make_embed_hook(store, llm, telemetry);
    core::MemoryMessage message;
    message.chat_id = 7;
    message.message_id = 55;
    message.sender_user_id = 11;
    message.direction = core::MessageDirection::incoming;
    message.text = "imported";
    message.created_at = at(1);

    REQUIRE(hook(core::SequentialTraceIdSource::for_index(6), message).result());
    {
        std::scoped_lock lock(store->mu);
        /* No save: the importer owns the row, and the hook only attaches the vector to it. */
        REQUIRE(store->saved.empty());
        REQUIRE(store->order == std::vector<std::string>{"embedding"});
        REQUIRE(store->embedding_ids == std::vector<core::MessageId>{55});
        REQUIRE(store->embedding_models == std::vector<std::string>{"nomic-embed-test"});
        REQUIRE(store->embedding_vectors == std::vector<std::vector<float>>{{1.0F, 0.0F}});
    }
    {
        std::scoped_lock lock(llm->mu);
        REQUIRE(llm->embedded == std::vector<std::string>{"imported"});
    }
    REQUIRE(telemetry->ok.load() == 1);

    llm->fail_with = core::ErrorCode::llm_unavailable;
    message.message_id = 56;
    message.text = "second";
    const auto refused = hook(core::SequentialTraceIdSource::for_index(7), message).result();
    REQUIRE_FALSE(refused);
    REQUIRE(refused.error().code == core::ErrorCode::llm_unavailable);
    {
        std::scoped_lock lock(store->mu);
        REQUIRE(store->embedding_ids == std::vector<core::MessageId>{55});
    }
    REQUIRE(telemetry->error.load() == 1);
}
