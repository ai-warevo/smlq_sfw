/** @file test_tools.cpp The tool loop: the round, call, result and time bounds, the replay, the fallback, an unknown
    tool and invalid arguments as results the model reads, cancellation between rounds, and the exposure bound */

#include "brain/turn_pipeline.hpp"
#include "core/events/channel.hpp"
#include "core/events/messaging.hpp"
#include "core/llm/illm_client.hpp"
#include "core/trace_id.hpp"
#include "core/tools/executor.hpp"

#include "handlers/turn_handler.hpp"
#include "prompt/budget_prompt_builder.hpp"
#include "testing.hpp"
#include "tools/tool_exposure.hpp"

#include <aw/tpl/threading/cancellation_token_source.hpp>
#include <aw/tpl/threading/tasks/spawn.hpp>
#include <aw/tpl/threading/tasks/task_group.hpp>
#include <aw/tobus/transports/in_process_bus.hpp>
#include <catch2/catch_test_macros.hpp>

#include <atomic>
#include <chrono>
#include <cstddef>
#include <cstdint>
#include <deque>
#include <expected>
#include <functional>
#include <memory>
#include <mutex>
#include <optional>
#include <string>
#include <utility>
#include <vector>

namespace ch = aw::smlq_sfw::core::channel;
namespace cllm = aw::smlq_sfw::core::llm;
namespace events = aw::smlq_sfw::core::events;
namespace tasks = aw::tpl::threading::tasks;
namespace btesting = aw::smlq_sfw::brain::testing;

namespace aw::smlq_sfw::brain {
namespace {

/* The model, scripted turn by turn: one scripted answer per reply call, then a plain reply. Every request's messages
   and tools are kept, because the replay and the exposure are what half these cases are about. A hook runs after each
   reply call, which is how a case advances the loop's clock or cancels the turn at a chosen round. */
struct ScriptedLlm final : cllm::ILLMClient {
    std::vector<cllm::GenerateResponse> replies;
    std::vector<std::vector<cllm::ChatMessage>> seen;
    std::vector<std::vector<core::ToolSpec>> exposed;
    std::function<void()> after_reply;
    std::atomic<int> reply_calls{0};
    std::atomic<int> mood_calls{0};
    std::atomic<int> streams{0};

    [[nodiscard]] tasks::Task<std::expected<cllm::GenerateResponse, core::Error>>
    generate(cllm::GenerateRequest request, aw::tpl::threading::CancellationToken) override {
        if (request.response_schema == cllm::ResponseSchema::mood) {
            ++mood_calls;
            co_return cllm::GenerateResponse{
                .reply = {}, .tool_calls = {}, .text = std::string{btesting::kNeutralMoodAnswer}};
        }
        const auto index = reply_calls.fetch_add(1);
        seen.push_back(request.messages);
        exposed.push_back(request.tools);
        if (after_reply) after_reply();
        if (static_cast<std::size_t>(index) < replies.size()) co_return replies.at(static_cast<std::size_t>(index));
        co_return cllm::GenerateResponse{.reply = "model says hi", .tool_calls = {}, .text = {}};
    }

    /* A stream reaches the interface's default — the buffered reply as one delta — and is counted: which turns the
       loop asks as a stream is what the cases below read. */
    [[nodiscard]] tasks::Task<std::expected<std::string, core::Error>>
    generate_streaming(cllm::GenerateRequest request, aw::tpl::threading::CancellationToken cancel,
                       cllm::delta_fn on_delta) override {
        ++streams;
        co_return co_await cllm::ILLMClient::generate_streaming(std::move(request), cancel, std::move(on_delta));
    }

    [[nodiscard]] tasks::Task<std::expected<cllm::EmbeddingResponse, core::Error>>
    embed(cllm::EmbeddingRequest) override {
        co_return cllm::EmbeddingResponse{.model = "scripted-embed", .vector = {1.0F, 0.0F}};
    }
};

/* The executor, scripted: the catalog it lists and one answer per call, with the failure a case scripts. It records
   every invocation, which is how a bound that stopped a call is observed. */
struct ScriptedExecutor final : core::IToolExecutor {
    core::ToolCatalog catalog;
    std::vector<core::ToolInvocation> invocations;
    std::function<std::string(const core::ToolInvocation&)> answer;
    std::function<std::optional<core::ErrorCode>(const core::ToolInvocation&)> fail;

    [[nodiscard]] core::ToolCatalog list_tools(core::TraceId) const override { return catalog; }

    [[nodiscard]] tasks::Task<std::expected<core::ToolResult, core::Error>>
    execute(core::ToolInvocation invocation, aw::tpl::threading::CancellationToken) override {
        invocations.push_back(invocation);
        if (const auto code = fail ? fail(invocation) : std::nullopt) {
            co_return std::unexpected(core::Error{*code, "scripted failure", invocation.trace_id});
        }
        co_return core::ToolResult{invocation.call.id, answer ? answer(invocation) : std::string{R"({"ok":true})"},
                                   false};
    }
};

/* One scripted turn: the text it wrote and the calls it asked for. A call's id is the test's, so a missing or
   repeated one is a case's own choice. */
cllm::GenerateResponse turn(std::string reply, std::vector<core::ToolCall> calls) {
    cllm::GenerateResponse answer;
    answer.reply = std::move(reply);
    answer.tool_calls = std::move(calls);
    return answer;
}

core::ToolCall call(std::string id, std::string name) {
    return core::ToolCall{std::move(id), std::move(name), R"({"q":"x"})"};
}

core::ToolSpec spec(std::string name, std::size_t description_chars = 20) {
    return core::ToolSpec{std::move(name), std::string(description_chars, 'd'), R"({"type":"object"})"};
}

events::TurnRequestEvent turn_event() {
    ch::MessageReceivedEvent evt;
    evt.trace_id = core::SequentialTraceIdSource::for_index(0x0123456789abcdef);
    evt.message.chat_id = 77;
    evt.message.message_id = 5;
    evt.message.sender_user_id = 424242;
    evt.message.text = "hello";
    return events::request_for(evt);
}

/* The pipeline over the scripted pieces, driven directly through the one handler: the rig a turn is the unit of. */
struct Rig {
    std::shared_ptr<aw::tobus::InProcessBus> bus = std::make_shared<aw::tobus::InProcessBus>();
    std::shared_ptr<ScriptedLlm> llm = std::make_shared<ScriptedLlm>();
    std::shared_ptr<ScriptedExecutor> executor = std::make_shared<ScriptedExecutor>();
    std::shared_ptr<btesting::RecordingTelemetry> telemetry = std::make_shared<btesting::RecordingTelemetry>();
    std::shared_ptr<btesting::FakeClock> clock = std::make_shared<btesting::FakeClock>();
    std::shared_ptr<btesting::NullMemoryStore> memory = std::make_shared<btesting::NullMemoryStore>();
    std::shared_ptr<btesting::TestPromptSource> prompt_source =
        std::make_shared<btesting::TestPromptSource>("companion");
    btesting::RecordingSleep sleep;
    std::mutex mu;
    std::vector<ch::SendMessageCommand> msgs;
    aw::tobus::Subscription sub;

    Rig() {
        sub = bus->subscribe<ch::SendMessageCommand>(
            // NOLINTNEXTLINE(cppcoreguidelines-avoid-capturing-lambda-coroutines) — never suspends
            [this](ch::SendMessageCommand cmd) -> tasks::Task<void> {
                std::scoped_lock lock(mu);
                msgs.push_back(std::move(cmd));
                co_return;
            });
    }

    [[nodiscard]] std::unique_ptr<TurnHandler> handler(std::int32_t rounds) const {
        return std::make_unique<TurnHandler>(std::make_shared<TurnPipeline>(
            bus, telemetry, llm, memory, std::make_shared<BudgetPromptBuilder>(),
            create_personality_engine(memory, telemetry), btesting::make_mood_engine(memory, telemetry),
            btesting::make_activity_engine(telemetry), prompt_source, ReplyStyle{false, {}},
            std::make_shared<btesting::FixedDelay>(std::chrono::milliseconds{0}), sleep,
            core::FactsConfig{.enabled = false}, core::UserId{}, [clock = clock] { return clock->t; },
            btesting::FixedWallClock{}, std::shared_ptr<core::IDeferredTurnStore>{}, core::PresenceConfig{},
            next_quiet_end_fn{}, executor, core::LlmToolsConfig{.max_rounds = rounds}));
    }

    /* One turn, run to completion. `cancel` lets a case cut the loop from inside the fake model. */
    std::exception_ptr run(std::int32_t rounds, aw::tpl::threading::CancellationTokenSource& cancel) const {
        std::exception_ptr failure;
        tasks::TaskGroup group;
        /* The handler owns the pipeline the coroutine runs on: it has to outlive the spawn. */
        const auto owner = handler(rounds);
        tasks::co_spawn(group, owner->handle_batch(std::deque<events::TurnRequestEvent>{turn_event()}, cancel.token()),
                        [&failure](std::exception_ptr e) { failure = e; });
        group.wait();
        bus->drain().wait();
        return failure;
    }

    std::vector<std::string> published() {
        std::scoped_lock lock(mu);
        std::vector<std::string> texts;
        texts.reserve(msgs.size());
        for (const auto& message : msgs)
            texts.push_back(message.message.text);
        return texts;
    }
};

/* The tool message a request carried for `call_id`, or empty. The replay is what the model is handed next, so it is
   the honest place to read a result from. */
std::string tool_content(const std::vector<cllm::ChatMessage>& messages, const std::string& call_id) {
    for (const auto& message : messages) {
        if (message.role == "tool" && message.tool_call_id == call_id) return message.content;
    }
    return {};
}

} // namespace

/* A plain reply is one round, no calls, no tools payload as far as the model is concerned — and that one round is
   asked as a stream, because with nothing to call it can only be the reply itself. */
TEST_CASE("brain: a text reply is one round, no tool call and a stream", "[brain][tools]") {
    Rig r;
    r.llm->replies.push_back(turn("Привет", {}));
    aw::tpl::threading::CancellationTokenSource cancel;
    REQUIRE(r.run(4, cancel) == nullptr);
    REQUIRE(r.published() == std::vector<std::string>{"Привет"});
    REQUIRE(r.llm->reply_calls.load() == 1);
    REQUIRE(r.llm->streams.load() == 1);
    REQUIRE(r.telemetry->tool_rounds.load() == 1);
    REQUIRE(r.executor->invocations.empty());
    REQUIRE(r.llm->seen.front().size() == 2); /* the persona and the message */
}

/* The loop: the model asks, the call runs under the trigger's chat and sender, and its result is replayed as one
   `role: "tool"` message under the call's own id before the model is asked again. */
TEST_CASE("brain: a tool call runs and its result is replayed before the next generation", "[brain][tools]") {
    Rig r;
    r.executor->catalog.specs.push_back(spec("look"));
    r.llm->replies.push_back(turn("", {call("c1", "look")}));
    r.llm->replies.push_back(turn("нашла", {}));
    aw::tpl::threading::CancellationTokenSource cancel;
    REQUIRE(r.run(4, cancel) == nullptr);

    REQUIRE(r.published() == std::vector<std::string>{"нашла"});
    REQUIRE(r.telemetry->tool_rounds.load() == 2);
    /* A catalog the model may call is never streamed: a round that asks for work has text that is context. */
    REQUIRE(r.llm->streams.load() == 0);
    REQUIRE(r.llm->exposed.front().size() == 1);
    REQUIRE(r.llm->exposed.at(1).size() == 1);
    REQUIRE(r.executor->invocations.size() == 1);
    const auto& invocation = r.executor->invocations.front();
    REQUIRE(invocation.trace_id == "0123456789abcdef");
    REQUIRE(invocation.chat_id == 77);
    REQUIRE(invocation.sender_user_id == 424242);
    REQUIRE(invocation.call.name == "look");
    REQUIRE(invocation.timeout == std::chrono::milliseconds{10'000});
    /* The second request carries the call turn and its answer, in that order. */
    const auto& replay = r.llm->seen.at(1);
    REQUIRE(replay.size() == 4);
    REQUIRE(replay.at(2).role == "assistant");
    REQUIRE(replay.at(2).tool_calls.size() == 1);
    REQUIRE(replay.at(2).tool_calls.front().id == "c1");
    REQUIRE(replay.at(3).role == "tool");
    REQUIRE(replay.at(3).tool_call_id == "c1");
    REQUIRE(replay.at(3).content == R"({"ok":true})");
}

/* Every call id is answered even when the server omitted or repeated one: the loop synthesizes the id from the round
   and the call, so the replay correlates by construction. */
TEST_CASE("brain: a missing or repeated call id is synthesized and every call is answered", "[brain][tools]") {
    Rig r;
    r.executor->catalog.specs.push_back(spec("look"));
    r.llm->replies.push_back(turn("", {call("", "look"), call("", "look")}));
    r.llm->replies.push_back(turn("готово", {}));
    aw::tpl::threading::CancellationTokenSource cancel;
    REQUIRE(r.run(4, cancel) == nullptr);

    REQUIRE(r.executor->invocations.size() == 2);
    REQUIRE(r.executor->invocations.at(0).call.id == "call_1_0");
    REQUIRE(r.executor->invocations.at(1).call.id == "call_1_1");
    const auto& replay = r.llm->seen.at(1);
    REQUIRE(replay.at(2).tool_calls.size() == 2);
    REQUIRE(replay.at(2).tool_calls.at(0).id == "call_1_0");
    REQUIRE(replay.at(2).tool_calls.at(1).id == "call_1_1");
    REQUIRE(replay.at(3).tool_call_id == "call_1_0");
    REQUIRE(replay.at(4).tool_call_id == "call_1_1");
}

/* A tool that refuses is read by the model and corrected from: an unknown name and invalid arguments are error
   results, never the chat's business and never a failed turn. */
TEST_CASE("brain: an unknown tool and invalid arguments are results the model corrects from", "[brain][tools]") {
    Rig r;
    r.executor->catalog.specs.push_back(spec("look"));
    r.executor->fail = [](const core::ToolInvocation& invocation) -> std::optional<core::ErrorCode> {
        return invocation.call.name == "nope" ? core::ErrorCode::tool_unknown : core::ErrorCode::tool_arguments_invalid;
    };
    r.llm->replies.push_back(turn("", {call("c1", "nope"), call("c2", "look")}));
    r.llm->replies.push_back(turn("попробую иначе", {}));
    aw::tpl::threading::CancellationTokenSource cancel;
    REQUIRE(r.run(4, cancel) == nullptr);
    REQUIRE(r.published() == std::vector<std::string>{"попробую иначе"});

    /* The loop's own answers to the two failures: each names its code, which is what the model reads. */
    const auto& replay = r.llm->seen.at(1);
    REQUIRE(tool_content(replay, "c1").contains("tool_unknown"));
    REQUIRE(tool_content(replay, "c2").contains("tool_arguments_invalid"));
}

/* Five calls in one turn: four run, and the fifth is answered with `tool_calls_exceeded` so its id is not left
   dangling in the replay. The client's own validator refuses more than four, so this is the loop's second line. */
TEST_CASE("brain: a round runs four calls and answers the rest with the exceeded error", "[brain][tools]") {
    Rig r;
    r.executor->catalog.specs.push_back(spec("look"));
    r.llm->replies.push_back(
        turn("", {call("c1", "look"), call("c2", "look"), call("c3", "look"), call("c4", "look"), call("c5", "look")}));
    r.llm->replies.push_back(turn("хватит", {}));
    aw::tpl::threading::CancellationTokenSource cancel;
    REQUIRE(r.run(4, cancel) == nullptr);

    REQUIRE(r.executor->invocations.size() == 4);
    /* Every call carries the turn's own chat, message and sender, which is what a tool acts on: the model's arguments
       name no chat, so there is nothing for it to point elsewhere (RULE-ACCESS-09). */
    for (const auto& invocation : r.executor->invocations) {
        REQUIRE(invocation.chat_id == 77);
        REQUIRE(invocation.message_id == 5);
        REQUIRE(invocation.sender_user_id == 424242);
    }
    const auto& replay = r.llm->seen.at(1);
    REQUIRE(tool_content(replay, "c5").contains("tool_calls_exceeded"));
}

/* The result budget is the message's, not the call's: a long result is cut at a character boundary to what is left,
   and a call with nothing left is answered with an explicit budget error rather than being left unanswered. */
TEST_CASE("brain: the result budget cuts a long result and answers the calls after it", "[brain][tools]") {
    Rig r;
    r.executor->catalog.specs.push_back(spec("look"));
    r.executor->answer = [](const core::ToolInvocation& invocation) {
        return invocation.call.id == "c1" ? std::string(1800, 'a') : std::string(2700, 'b');
    };
    r.llm->replies.push_back(turn("", {call("c1", "look"), call("c2", "look"), call("c3", "look")}));
    r.llm->replies.push_back(turn("ок", {}));
    aw::tpl::threading::CancellationTokenSource cancel;
    REQUIRE(r.run(4, cancel) == nullptr);

    const auto& replay = r.llm->seen.at(1);
    /* c1 used 600 of the 1,000-token budget; c2's 900 is cut to the 400 left, which is 1,200 characters. */
    REQUIRE(tool_content(replay, "c1").size() == 1800);
    REQUIRE(tool_content(replay, "c2").size() == 1200);
    REQUIRE(tool_content(replay, "c3").contains("budget"));
}

/* The round bound: a model that keeps asking is stopped by the setting, and the reply it never wrote is the fixed
   fallback — never silence. */
TEST_CASE("brain: the round bound ends the turn with the fallback when no text was ever written", "[brain][tools]") {
    Rig r;
    r.executor->catalog.specs.push_back(spec("look"));
    r.llm->replies.push_back(turn("", {call("c1", "look")}));
    r.llm->replies.push_back(turn("", {call("c2", "look")}));
    aw::tpl::threading::CancellationTokenSource cancel;
    REQUIRE(r.run(2, cancel) == nullptr);

    REQUIRE(r.published() == std::vector<std::string>{std::string{TurnPipeline::kFallbackReply}});
    REQUIRE(r.llm->reply_calls.load() == 2);
    REQUIRE(r.telemetry->tool_rounds.load() == 2);
    /* Two rounds, but the second turn's call has no generation left to read it: one call ran. */
    REQUIRE(r.executor->invocations.size() == 1);
}

/* The round bound with text in hand: the last text the model wrote is the reply, because it is a better answer than
   an apology about a loop it never saw. */
TEST_CASE("brain: the round bound keeps the last text the model wrote", "[brain][tools]") {
    Rig r;
    r.executor->catalog.specs.push_back(spec("look"));
    r.llm->replies.push_back(turn("", {call("c1", "look")}));
    r.llm->replies.push_back(turn("почти", {call("c2", "look")}));
    aw::tpl::threading::CancellationTokenSource cancel;
    REQUIRE(r.run(2, cancel) == nullptr);

    REQUIRE(r.published() == std::vector<std::string>{"почти"});
    REQUIRE(r.executor->invocations.size() == 1);
}

/* The message's ninety seconds: the loop stops asking once it has spent them, before another generation. */
TEST_CASE("brain: the message's time budget stops the loop between rounds", "[brain][tools]") {
    Rig r;
    r.executor->catalog.specs.push_back(spec("look"));
    r.llm->replies.push_back(turn("", {call("c1", "look")}));
    r.llm->after_reply = [clock = r.clock] { clock->advance(std::chrono::milliseconds{95'000}); };
    aw::tpl::threading::CancellationTokenSource cancel;
    REQUIRE(r.run(4, cancel) == nullptr);

    REQUIRE(r.llm->reply_calls.load() == 1);
    REQUIRE(r.executor->invocations.empty());
    REQUIRE(r.published() == std::vector<std::string>{std::string{TurnPipeline::kFallbackReply}});
}

/* The per-tool deadline is ten seconds, narrowed by what the message has left, so a tool can never outlive the turn
   that asked for it. */
TEST_CASE("brain: the per-tool deadline is ten seconds narrowed by the message budget", "[brain][tools]") {
    Rig r;
    r.executor->catalog.specs.push_back(spec("look"));
    r.llm->replies.push_back(turn("", {call("c1", "look")}));
    r.llm->replies.push_back(turn("готово", {}));
    r.llm->after_reply = [clock = r.clock] { clock->advance(std::chrono::milliseconds{85'000}); };
    aw::tpl::threading::CancellationTokenSource cancel;
    REQUIRE(r.run(4, cancel) == nullptr);

    REQUIRE(r.executor->invocations.size() == 1);
    REQUIRE(r.executor->invocations.front().timeout == std::chrono::milliseconds{5'000});
}

/* Cancellation between rounds is the shutdown path: no call runs and nothing is published, because the turn is gone
   and no one is left to read a result. */
TEST_CASE("brain: cancellation between rounds executes nothing and publishes nothing", "[brain][tools]") {
    Rig r;
    r.executor->catalog.specs.push_back(spec("look"));
    r.llm->replies.push_back(turn("", {call("c1", "look")}));
    aw::tpl::threading::CancellationTokenSource cancel;
    r.llm->after_reply = [&cancel] { cancel.cancel(); };
    REQUIRE(r.run(4, cancel) != nullptr);

    REQUIRE(r.llm->reply_calls.load() == 1);
    REQUIRE(r.executor->invocations.empty());
    REQUIRE(r.published().empty());
    /* The attempt is still the loop's one observation. */
    REQUIRE(r.telemetry->tool_rounds.load() == 1);
}

/* The exposure is the prompt's, not the registry's: at most eight tools and 1,200 characters of payload, and a
   catalog that outgrows either is cut rather than truncated mid-tool. */
TEST_CASE("brain: the exposed catalog is cut to eight tools and 1,200 characters", "[brain][tools]") {
    Rig r;
    r.executor->catalog.specs.reserve(9);
    for (int index = 0; index < 9; ++index)
        r.executor->catalog.specs.push_back(spec("tool" + std::to_string(index), 10));
    r.llm->replies.push_back(turn("ok", {}));
    aw::tpl::threading::CancellationTokenSource cancel;
    REQUIRE(r.run(4, cancel) == nullptr);
    REQUIRE(r.llm->exposed.front().size() == 8);

    /* One description long enough to spend the whole reserve leaves nothing to expose. */
    r.executor->catalog.specs = {spec("look", 5000)};
    r.llm->replies.push_back(turn("ok", {}));
    REQUIRE(r.run(4, cancel) == nullptr);
    REQUIRE(r.llm->exposed.back().empty());
    REQUIRE(exposed_tools(core::ToolCatalog{.version = 1, .specs = {spec("a")}}, "0123456789abcdef").size() == 1);
}

} // namespace aw::smlq_sfw::brain
