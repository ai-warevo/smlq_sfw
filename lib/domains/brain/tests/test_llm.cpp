#include "brain/orchestrator.hpp"
#include "core/events/channel.hpp"
#include "core/events/messaging.hpp"
#include "core/llm/illm_client.hpp"

#include "echo_handler.hpp"
#include "llm_handler.hpp"
#include "testing.hpp"

#include <aw/tpl/threading/tasks/task.hpp>
#include <aw/tobus/transports/in_process_bus.hpp>
#include <catch2/catch_test_macros.hpp>
#include <spdlog/spdlog.h>

#include <atomic>
#include <chrono>
#include <future>
#include <memory>
#include <mutex>
#include <optional>
#include <string>
#include <utility>
#include <vector>

namespace ch = aw::smlq_sfw::core::channel;
namespace cllm = aw::smlq_sfw::core::llm;
namespace btesting = aw::smlq_sfw::brain::testing;

namespace aw::smlq_sfw::brain {
namespace {

struct CountingTelemetry final : core::ITelemetry {
    std::atomic<int> observed{0};
    std::promise<void> completed;
    void observe_processing(std::chrono::duration<double>) override {
        ++observed;
        completed.set_value();
    }
};

/* The model, scripted: records what it was asked and answers with a fixed reply or a fixed error. The answer is
   ready at once, so the only real-time element left in the graph is the presence pause, which the rig fakes. */
struct ScriptedLlm final : cllm::ILLMClient {
    std::atomic<int> calls{0};
    std::vector<cllm::ChatMessage> last_messages;
    std::string last_trace;
    std::mutex mu;
    std::optional<core::ErrorCode> fail_with;

    aw::tpl::threading::tasks::Task<std::expected<cllm::GenerateResponse, core::Error>>
    generate(cllm::GenerateRequest request, aw::tpl::threading::CancellationToken) override {
        ++calls;
        std::scoped_lock lock(mu);
        last_messages = request.messages;
        last_trace = request.trace_id;
        if (fail_with) {
            co_return std::unexpected(core::Error{*fail_with, "scripted failure", request.trace_id});
        }
        co_return cllm::GenerateResponse{
            .reply = "model says hi", .actions = {}, .prompt_tokens = 5, .completion_tokens = 2};
    }
};

struct Capture {
    std::mutex mu;
    std::vector<ch::SendMessageCommand> msgs;
    std::vector<ch::SendTypingCommand> typing;
};

struct Rig {
    std::shared_ptr<aw::tobus::InProcessBus> bus = std::make_shared<aw::tobus::InProcessBus>();
    std::shared_ptr<Capture> cap = std::make_shared<Capture>();
    std::shared_ptr<CountingTelemetry> telemetry = std::make_shared<CountingTelemetry>();
    std::shared_ptr<ScriptedLlm> llm = std::make_shared<ScriptedLlm>();
    btesting::RecordingSleep sleep;
    aw::tobus::Subscription sub_msg;
    aw::tobus::Subscription sub_typing;

    Rig() {
        const auto capture = cap;
        sub_msg = bus->subscribe<ch::SendMessageCommand>(
            // NOLINTNEXTLINE(cppcoreguidelines-avoid-capturing-lambda-coroutines) — never suspends
            [capture](ch::SendMessageCommand cmd) -> aw::tpl::threading::tasks::Task<void> {
                std::scoped_lock lk(capture->mu);
                capture->msgs.push_back(std::move(cmd));
                co_return;
            });
        sub_typing = bus->subscribe<ch::SendTypingCommand>(
            // NOLINTNEXTLINE(cppcoreguidelines-avoid-capturing-lambda-coroutines) — never suspends
            [capture](ch::SendTypingCommand cmd) -> aw::tpl::threading::tasks::Task<void> {
                std::scoped_lock lk(capture->mu);
                capture->typing.push_back(std::move(cmd));
                co_return;
            });
    }

    [[nodiscard]] std::unique_ptr<Orchestrator>
    make_brain(std::chrono::milliseconds delay = std::chrono::milliseconds{0},
               std::string system_prompt = "you are a companion") const {
        auto orchestrator = std::make_unique<Orchestrator>(bus);
        orchestrator->add_handler<ch::MessageReceivedEvent>(std::make_unique<LlmHandler>(
            bus, telemetry, llm, std::make_shared<btesting::FixedDelay>(delay), sleep, std::move(system_prompt)));
        return orchestrator;
    }

    void publish_and_settle(Orchestrator& brain, ch::MessageReceivedEvent evt) const {
        auto completed = telemetry->completed.get_future();
        bus->publish(std::move(evt));
        REQUIRE(completed.wait_for(std::chrono::seconds{2}) == std::future_status::ready);
        brain.stop();
    }
};

ch::MessageReceivedEvent ping() {
    ch::MessageReceivedEvent evt;
    evt.trace_id = "0123456789abcdef";
    evt.message.chat_id = 77;
    evt.message.message_id = 5;
    evt.message.text = "hello";
    return evt;
}

} // namespace

TEST_CASE("brain: llm reply carries the trace, the chat and reply_to, after the typing indicator", "[brain][llm]") {
    Rig r;
    auto brain = r.make_brain();
    brain->start();
    r.publish_and_settle(*brain, ping());

    std::scoped_lock lk(r.cap->mu);
    REQUIRE(r.cap->typing.size() == 1);
    REQUIRE(r.cap->typing.at(0).chat_id == 77);
    REQUIRE(r.cap->msgs.size() == 1);
    REQUIRE(r.cap->msgs.at(0).message.text == "model says hi");
    REQUIRE(r.cap->msgs.at(0).message.chat_id == 77);
    REQUIRE(r.cap->msgs.at(0).message.reply_to_message_id == 5);
    REQUIRE(r.cap->msgs.at(0).trace_id == "0123456789abcdef");
    REQUIRE(r.telemetry->observed == 1);
}

/* The prompt is the system text the composition root chose, then the husband's message — nothing else: no
   context, because nothing stores a conversation until Beta 1. The trace crosses the LLM seam unchanged. */
TEST_CASE("brain: the model is asked with the system prompt and the message, under the message's trace",
          "[brain][llm]") {
    Rig r;
    auto brain = r.make_brain(std::chrono::milliseconds{0}, "you are SmlqSfw");
    brain->start();
    r.publish_and_settle(*brain, ping());

    std::scoped_lock lk(r.llm->mu);
    REQUIRE(r.llm->calls.load() == 1);
    REQUIRE(r.llm->last_trace == "0123456789abcdef");
    REQUIRE(r.llm->last_messages.size() == 2);
    REQUIRE(r.llm->last_messages.at(0).role == "system");
    REQUIRE(r.llm->last_messages.at(0).content == "you are SmlqSfw");
    REQUIRE(r.llm->last_messages.at(1).role == "user");
    REQUIRE(r.llm->last_messages.at(1).content == "hello");
}

/* The Alpha 1 presence pause survives the model: the delay the policy picks is slept before the model is asked,
   and the typing indicator is already on the bus while the pause runs. */
TEST_CASE("brain: llm sleeps the policy's delay after typing and before asking the model", "[brain][llm]") {
    Rig r;
    auto brain = r.make_brain(std::chrono::milliseconds{4242});
    brain->start();
    r.publish_and_settle(*brain, ping());

    REQUIRE(*r.sleep.asked == std::vector<std::chrono::milliseconds>{std::chrono::milliseconds{4242}});
    std::scoped_lock lk(r.cap->mu);
    REQUIRE(r.cap->typing.size() == 1);
    REQUIRE(r.llm->calls.load() == 1);
}

/* A generation that fails after the client's own retries is still answered: silence would leave a question
   hanging. The fallback is the fixed text, under the same trace, and the failure is logged as an Error. */
TEST_CASE("brain: a failed generation publishes the fallback reply and logs the error", "[brain][llm]") {
    btesting::LogCapture logs;
    Rig r;
    r.llm->fail_with = core::ErrorCode::llm_unavailable;
    auto brain = r.make_brain();
    brain->start();
    r.publish_and_settle(*brain, ping());

    std::scoped_lock lk(r.cap->mu);
    REQUIRE(r.cap->msgs.size() == 1);
    REQUIRE(r.cap->msgs.at(0).message.text == LlmHandler::kFallbackReply);
    REQUIRE(r.cap->msgs.at(0).trace_id == "0123456789abcdef");
    REQUIRE_FALSE(logs.line_containing(spdlog::level::err, "llm failed").empty());
}

} // namespace aw::smlq_sfw::brain
