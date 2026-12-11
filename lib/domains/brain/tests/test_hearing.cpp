/** @file test_hearing.cpp Hearing's stage in the turn: a note's transcript reaches the prompt with its provenance and
    the store as one `MediaTextEvent`, a note that cannot be heard is answered with the fallback, a typed message asks
    no transcriber, and a note the sleep gate takes keeps its transcript in the queue */

#include "deferred_fixture.hpp"

#include "brain/personality.hpp"
#include "brain/turn_pipeline.hpp"
#include "core/channel/message.hpp"
#include "core/channel/queries.hpp"
#include "core/events/channel.hpp"
#include "core/events/memory.hpp"
#include "core/events/turn.hpp"
#include "core/llm/illm_client.hpp"
#include "core/media/imedia.hpp"
#include "core/trace_id.hpp"

#include "prompt/budget_prompt_builder.hpp"
#include "testing.hpp"

#include <aw/tpl/threading/cancellation_token_source.hpp>
#include <aw/tobus/transports/in_process_bus.hpp>
#include <catch2/catch_test_macros.hpp>
#include <spdlog/spdlog.h>

#include <array>
#include <atomic>
#include <chrono>
#include <cstdint>
#include <expected>
#include <memory>
#include <mutex>
#include <optional>
#include <string>
#include <string_view>
#include <utility>
#include <vector>

namespace btesting = aw::smlq_sfw::brain::testing;
namespace ch = aw::smlq_sfw::core::channel;
namespace cllm = aw::smlq_sfw::core::llm;
namespace dfix = aw::smlq_sfw::brain::testing::deferred;
namespace events = aw::smlq_sfw::core::events;

namespace aw::smlq_sfw::brain {
namespace {

/* The note the channel published: Telegram's handle, its size and its length, and no text — the words are what the
   turn asks for. */
ch::IncomingMessage voice_note(std::int32_t duration_seconds = 42) {
    ch::IncomingMessage message;
    message.chat_id = 77;
    message.message_id = 5;
    message.sender_user_id = 11;
    message.received_at = dfix::ts(btesting::utc_at(dfix::kNightDay, 23, 30));
    ch::Attachment attachment;
    attachment.kind = ch::MediaKind::voice;
    attachment.file_id = 9001;
    attachment.unique_id = "u-9001";
    attachment.size_bytes = 4096;
    attachment.duration_seconds = duration_seconds;
    message.attachment = std::move(attachment);
    return message;
}

/* The channel's read side, scripted at the one query hearing uses: the bytes of the file, or one failure. The other
   five answer nothing, because a turn never asks them. */
struct ScriptedQueries final : ch::IChannelQueries {
    std::string bytes = "ogg-bytes";
    std::optional<core::ErrorCode> fail_with;
    std::atomic<int> downloads{0};
    std::mutex mu;
    core::FileId asked = 0;

    [[nodiscard]] core::FileId last_file_id() {
        std::scoped_lock lock(mu);
        return asked;
    }

    [[nodiscard]] aw::tpl::threading::tasks::Task<std::expected<std::string, core::Error>>
    download_media(core::TraceId trace_id, core::FileId file_id) override {
        ++downloads;
        {
            std::scoped_lock lock(mu);
            asked = file_id;
        }
        if (fail_with) co_return std::unexpected(core::Error{*fail_with, "scripted download failure", trace_id});
        co_return bytes;
    }

    [[nodiscard]] aw::tpl::threading::tasks::Task<std::expected<std::vector<ch::ChatInfo>, core::Error>>
    list_chats(core::TraceId) override {
        co_return std::vector<ch::ChatInfo>{};
    }
    [[nodiscard]] aw::tpl::threading::tasks::Task<std::expected<std::vector<ch::HistoryMessage>, core::Error>>
    history_around(core::TraceId, core::ChatId, core::MessageId) override {
        co_return std::vector<ch::HistoryMessage>{};
    }
    [[nodiscard]] aw::tpl::threading::tasks::Task<std::expected<std::vector<ch::HistoryMessage>, core::Error>>
    search_messages(core::TraceId, core::ChatId, std::string) override {
        co_return std::vector<ch::HistoryMessage>{};
    }
    [[nodiscard]] aw::tpl::threading::tasks::Task<std::expected<std::vector<ch::ChatInfo>, core::Error>>
    search_chats(core::TraceId, std::string) override {
        co_return std::vector<ch::ChatInfo>{};
    }
    [[nodiscard]] aw::tpl::threading::tasks::Task<std::expected<ch::AvailableReactions, core::Error>>
    available_reactions(core::TraceId, core::ChatId) override {
        co_return ch::AvailableReactions{};
    }
};

/* The speech client, scripted: one transcript or one failure, and what it was asked. */
struct ScriptedTranscriber final : core::media::ITranscriber {
    std::string answer = "его слова";
    std::optional<core::ErrorCode> fail_with;
    std::atomic<int> calls{0};
    std::mutex mu;
    core::media::AudioRequest asked;

    [[nodiscard]] aw::tpl::threading::tasks::Task<std::expected<core::media::Transcript, core::Error>>
    transcribe(core::media::AudioRequest request, aw::tpl::threading::CancellationToken) override {
        ++calls;
        {
            std::scoped_lock lock(mu);
            asked = request;
        }
        if (fail_with)
            co_return std::unexpected(core::Error{*fail_with, "scripted transcription failure", request.trace_id});
        co_return core::media::Transcript{.text = answer, .language = "ru"};
    }
};

/* The model, scripted: records the prompt it was asked and answers the mood proposal with the neutral delta, so a
   reply assertion is never disturbed by the tail that follows it. */
struct ScriptedLlm final : cllm::ILLMClient {
    std::atomic<int> reply_calls{0};
    std::vector<cllm::ChatMessage> last_messages;
    std::mutex mu;

    [[nodiscard]] aw::tpl::threading::tasks::Task<std::expected<cllm::GenerateResponse, core::Error>>
    generate(cllm::GenerateRequest request, aw::tpl::threading::CancellationToken) override {
        if (request.response_schema == cllm::ResponseSchema::mood) {
            co_return cllm::GenerateResponse{
                .reply = {}, .tool_calls = {}, .text = std::string{btesting::kNeutralMoodAnswer}};
        }
        ++reply_calls;
        {
            std::scoped_lock lock(mu);
            last_messages = request.messages;
        }
        co_return cllm::GenerateResponse{
            .reply = "model says hi", .tool_calls = {}, .text = {}, .prompt_tokens = 5, .completion_tokens = 2};
    }
    [[nodiscard]] aw::tpl::threading::tasks::Task<std::expected<cllm::EmbeddingResponse, core::Error>>
    embed(cllm::EmbeddingRequest) override {
        co_return cllm::EmbeddingResponse{.model = "scripted-embed", .vector = {1.0F, 0.0F}};
    }
};

struct Capture {
    std::mutex mu;
    std::vector<ch::SendMessageCommand> replies;
    std::vector<ch::SendTypingCommand> typings;
    std::vector<events::MediaTextEvent> media;
};

/* One turn on the rig, to completion: the exception it raised, then the bus drained so every command it published is
   captured. */
struct Rig {
    std::shared_ptr<aw::tobus::InProcessBus> bus = std::make_shared<aw::tobus::InProcessBus>();
    std::shared_ptr<Capture> cap = std::make_shared<Capture>();
    std::shared_ptr<ScriptedLlm> llm = std::make_shared<ScriptedLlm>();
    std::shared_ptr<ScriptedQueries> queries = std::make_shared<ScriptedQueries>();
    std::shared_ptr<ScriptedTranscriber> transcriber = std::make_shared<ScriptedTranscriber>();
    std::shared_ptr<btesting::NullMemoryStore> memory = std::make_shared<btesting::NullMemoryStore>();
    std::shared_ptr<btesting::RecordingTelemetry> telemetry = std::make_shared<btesting::RecordingTelemetry>();
    btesting::RecordingSleep sleep;
    aw::tpl::threading::CancellationTokenSource cancel;
    std::vector<aw::tobus::Subscription> subscriptions;

    Rig() {
        const auto capture = cap;
        subscriptions.push_back(bus->subscribe<ch::SendMessageCommand>(
            // NOLINTNEXTLINE(cppcoreguidelines-avoid-capturing-lambda-coroutines) — never suspends
            [capture](ch::SendMessageCommand cmd) -> aw::tpl::threading::tasks::Task<void> {
                std::scoped_lock lock(capture->mu);
                capture->replies.push_back(std::move(cmd));
                co_return;
            }));
        subscriptions.push_back(bus->subscribe<ch::SendTypingCommand>(
            // NOLINTNEXTLINE(cppcoreguidelines-avoid-capturing-lambda-coroutines) — never suspends
            [capture](ch::SendTypingCommand cmd) -> aw::tpl::threading::tasks::Task<void> {
                std::scoped_lock lock(capture->mu);
                capture->typings.push_back(cmd);
                co_return;
            }));
        subscriptions.push_back(bus->subscribe<events::MediaTextEvent>(
            // NOLINTNEXTLINE(cppcoreguidelines-avoid-capturing-lambda-coroutines) — never suspends
            [capture](events::MediaTextEvent evt) -> aw::tpl::threading::tasks::Task<void> {
                std::scoped_lock lock(capture->mu);
                capture->media.push_back(std::move(evt));
                co_return;
            }));
    }

    [[nodiscard]] std::shared_ptr<brain::TurnPipeline> make_pipeline() const {
        return std::make_shared<brain::TurnPipeline>(
            bus, telemetry, llm, memory, std::make_shared<brain::BudgetPromptBuilder>(),
            create_personality_engine(memory, telemetry), btesting::make_mood_engine(memory, telemetry),
            btesting::make_activity_engine(telemetry), std::make_shared<btesting::TestPromptSource>("companion"),
            brain::ReplyStyle{false, {}}, std::make_shared<btesting::FixedDelay>(std::chrono::milliseconds{0}), sleep,
            core::FactsConfig{.enabled = false}, core::UserId{}, btesting::FakeClock{}, btesting::FixedWallClock{},
            /* The sleep gate and the tools: off — this file is about hearing alone. */
            nullptr, core::PresenceConfig{}, brain::next_quiet_end_fn{}, nullptr, core::LlmToolsConfig{}, queries,
            transcriber);
    }

    [[nodiscard]] std::exception_ptr run(const std::shared_ptr<brain::TurnPipeline>& pipeline,
                                         brain::TurnInput input) const {
        const auto failure = dfix::wait_for(pipeline->run(std::move(input), cancel.token()));
        bus->drain().wait();
        return failure;
    }
};

/* Whether some captured line, at any level, carries `what`: what a note's words, its bytes and its handle must never
   be found in. */
bool logged(btesting::LogCapture& logs, std::string_view what) {
    for (const auto level : {spdlog::level::trace, spdlog::level::debug, spdlog::level::info, spdlog::level::warn,
                             spdlog::level::err, spdlog::level::critical}) {
        if (!logs.line_containing(level, what).empty()) return true;
    }
    return false;
}

brain::TurnInput voice_turn() {
    return brain::TurnInput{
        core::SequentialTraceIdSource::for_index(1), 77, 5, events::TurnTrigger::inbound, {voice_note()}};
}

} // namespace

TEST_CASE("brain: a voice note is answered from its transcript, with the note's provenance", "[brain][hearing]") {
    Rig r;
    btesting::LogCapture logs;
    auto pipeline = r.make_pipeline();
    REQUIRE(r.run(pipeline, voice_turn()) == nullptr);

    /* The channel's bytes were what the transcriber read, and they were asked for by Telegram's handle. */
    REQUIRE(r.queries->downloads.load() == 1);
    REQUIRE(r.queries->last_file_id() == 9001);
    REQUIRE(r.transcriber->calls.load() == 1);
    {
        std::scoped_lock lock(r.transcriber->mu);
        REQUIRE(r.transcriber->asked.bytes == "ogg-bytes");
        /* Telegram's voice notes are OGG/Opus, and the channel's attachment carries no mime to name it. */
        REQUIRE(r.transcriber->asked.mime == "audio/ogg");
        /* The trace reaches the client unchanged: its own log lines and counters are found by it. */
        REQUIRE(r.transcriber->asked.trace_id == core::SequentialTraceIdSource::for_index(1));
    }
    /* The transcript is the prompt's own field: the note's kind and length in front of it, as the last message. */
    {
        std::scoped_lock lock(r.llm->mu);
        REQUIRE(r.llm->last_messages.back().role == "user");
        REQUIRE(r.llm->last_messages.back().content == "[voice note 42 s] его слова");
    }
    {
        std::scoped_lock lock(r.cap->mu);
        REQUIRE(r.cap->typings.size() == 1);
        REQUIRE(r.cap->replies.size() == 1);
        REQUIRE(r.cap->replies.at(0).message.text == "model says hi");
        REQUIRE(r.cap->replies.at(0).message.reply_to_message_id == 5);
        /* One event for the store, carrying everything the row needs — the sender, the message's own date and the kind
           — so the transcript is recallable months later without the reply waiting for the embedding. */
        REQUIRE(r.cap->media.size() == 1);
        const auto& evt = r.cap->media.front();
        REQUIRE(evt.chat_id == 77);
        REQUIRE(evt.message_id == 5);
        REQUIRE(evt.sender_user_id == 11);
        REQUIRE(evt.kind == core::MessageKind::voice);
        REQUIRE(evt.text == "его слова");
        REQUIRE(evt.trace_id == core::SequentialTraceIdSource::for_index(1));
    }
    /* The words, the bytes and the file's handle stay out of the log; the outcome is what a reader gets. */
    REQUIRE_FALSE(logged(logs, "его слова"));
    REQUIRE_FALSE(logged(logs, "ogg-bytes"));
    REQUIRE_FALSE(logged(logs, "9001"));
    REQUIRE_FALSE(logs.line_containing(spdlog::level::debug, "brain: note transcribed").empty());
}

TEST_CASE("brain: a note that cannot be heard is answered with the fallback, never a generation", "[brain][hearing]") {
    btesting::LogCapture logs;
    Rig r;
    auto pipeline = r.make_pipeline();
    const auto note = voice_turn();

    SECTION("the transcriber fails") {
        r.transcriber->fail_with = core::ErrorCode::transcription_fail;
        REQUIRE(r.run(pipeline, note) == nullptr);
        REQUIRE_FALSE(logs.line_containing(spdlog::level::warn, "brain: transcription failed").empty());
    }
    SECTION("the bytes never arrive") {
        r.queries->fail_with = core::ErrorCode::media_download_fail;
        REQUIRE(r.run(pipeline, note) == nullptr);
        REQUIRE_FALSE(logs.line_containing(spdlog::level::warn, "brain: note unavailable").empty());
        /* A file that could not be downloaded never reached the transcriber. */
        REQUIRE(r.transcriber->calls.load() == 0);
    }
    /* The same answer either way: one short sentence, rendered like every reply, and nothing else asked of the model. */
    REQUIRE(r.llm->reply_calls.load() == 0);
    {
        std::scoped_lock lock(r.cap->mu);
        REQUIRE(r.cap->replies.size() == 1);
        REQUIRE(r.cap->replies.at(0).message.text == brain::TurnPipeline::kHearingFallbackReply);
        REQUIRE(r.cap->replies.at(0).message.reply_to_message_id == 5);
        /* Nothing was heard, so nothing is stored: the event is a fact about a transcript. */
        REQUIRE(r.cap->media.empty());
    }
}

TEST_CASE("brain: a typed message asks no transcriber and its prompt is unchanged", "[brain][hearing]") {
    Rig r;
    auto pipeline = r.make_pipeline();
    const brain::TurnInput typed{
        core::SequentialTraceIdSource::for_index(2),
        77,
        6,
        events::TurnTrigger::inbound,
        {ch::IncomingMessage{77, 6, 11, dfix::ts(btesting::utc_at(dfix::kNightDay, 23, 30)), "hello", std::nullopt}}};
    REQUIRE(r.run(pipeline, typed) == nullptr);

    REQUIRE(r.queries->downloads.load() == 0);
    REQUIRE(r.transcriber->calls.load() == 0);
    {
        std::scoped_lock lock(r.llm->mu);
        REQUIRE(r.llm->last_messages.back().content == "hello");
    }
    {
        std::scoped_lock lock(r.cap->mu);
        REQUIRE(r.cap->media.empty());
        REQUIRE(r.cap->replies.size() == 1);
    }
}

/* The note is heard before the sleep gate, because a deferred burst is stored as text alone: a note the queue took
   would otherwise be answered in the morning from an empty message. */
TEST_CASE("brain: a note deferred to the morning keeps its transcript in the queue", "[brain][hearing][deferred]") {
    dfix::Rig r;
    auto presence = core::PresenceConfig{};
    presence.defer_replies = true;
    const auto night = btesting::utc_at(dfix::kNightDay, 23, 30);
    auto queries = std::make_shared<ScriptedQueries>();
    auto transcriber = std::make_shared<ScriptedTranscriber>();
    auto pipeline = r.make_pipeline(presence, night, dfix::due_next_morning(), queries, transcriber);

    const auto note = brain::TurnInput{
        core::SequentialTraceIdSource::for_index(3), dfix::kChat, 5, events::TurnTrigger::inbound, {voice_note()}};
    REQUIRE(r.run(pipeline, note) == nullptr);

    /* Nothing is shown and nothing is generated: the row waits for the window to end, and it holds the words. */
    REQUIRE(r.sent() == 0);
    REQUIRE(r.typed() == 0);
    REQUIRE(transcriber->calls.load() == 1);
    {
        std::scoped_lock lock(r.deferred->mu);
        REQUIRE(r.deferred->saved.size() == 1);
        REQUIRE(r.deferred->saved.front().text == "его слова");
        REQUIRE(r.deferred->saved.front().message_id == 5);
        REQUIRE(r.deferred->saved.front().due_at == dfix::ts(btesting::utc_at(dfix::kMorningDay, 8, 0)));
    }
}

} // namespace aw::smlq_sfw::brain
