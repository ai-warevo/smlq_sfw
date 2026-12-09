/** @file test_prompt.cpp The budget table, the estimator, the window's whole-message cut and the burst's ordering */

#include "brain/prompt_builder.hpp"
#include "core/channel/message.hpp"
#include "core/storage/memory_store.hpp"

#include "prompt/budget_prompt_builder.hpp"
#include "prompt/token_budget.hpp"

#include <catch2/catch_test_macros.hpp>

#include <chrono>
#include <cstddef>
#include <cstdint>
#include <string>
#include <vector>

namespace brain = aw::smlq_sfw::brain;
namespace core = aw::smlq_sfw::core;

namespace {

core::channel::IncomingMessage incoming(core::MessageId id, std::string text) {
    core::channel::IncomingMessage message;
    message.chat_id = 7;
    message.message_id = id;
    message.sender_user_id = 11;
    message.text = std::move(text);
    return message;
}

core::MemoryMessage stored(core::MessageId id, std::string text, core::MessageDirection direction) {
    core::MemoryMessage message;
    message.chat_id = 7;
    message.message_id = id;
    message.sender_user_id = direction == core::MessageDirection::outgoing ? 1 : 11;
    message.direction = direction;
    message.text = std::move(text);
    return message;
}

/* `bytes` ASCII bytes: an estimate of exactly ceil(bytes / 3) tokens. */
std::string text_of(std::size_t bytes, char fill = 'a') {
    const std::string text(bytes, fill);
    return text;
}

} // namespace

/* The numbers in docs/ARCHITECTURE.md § Prompt budget and docs/MEMORY.md: the prose and the code move together. */
TEST_CASE("brain: the prompt budget is the documented one", "[brain][prompt]") {
    STATIC_REQUIRE(brain::PromptBudget::context_tokens == 8192);
    STATIC_REQUIRE(brain::PromptBudget::system_tokens == 1200);
    STATIC_REQUIRE(brain::PromptBudget::current_message_tokens == 800);
    STATIC_REQUIRE(brain::PromptBudget::task_instructions_tokens == 700);
    STATIC_REQUIRE(brain::PromptBudget::output_tokens == 1100);
    STATIC_REQUIRE(brain::PromptBudget::recent_context_tokens == 2000);
    STATIC_REQUIRE(brain::PromptBudget::recent_message_limit == 24);
    STATIC_REQUIRE(brain::PromptBudget::optional_tokens == 4392);
}

TEST_CASE("brain: the token estimate over-counts rather than under-counts", "[brain][prompt]") {
    REQUIRE(brain::detail::estimate_tokens("") == 0);
    REQUIRE(brain::detail::estimate_tokens("a") == 1);
    REQUIRE(brain::detail::estimate_tokens("abc") == 1);
    REQUIRE(brain::detail::estimate_tokens("abcd") == 2);
    REQUIRE(brain::detail::estimate_tokens(text_of(2400)) == 800);
}

TEST_CASE("brain: the prompt is the system text, the stored window and the current message", "[brain][prompt]") {
    brain::BudgetPromptBuilder builder;
    brain::PromptRequest request;
    request.system_prompt = "you are a companion";
    /* The store returns newest first; the builder reverses into chronological turns. */
    request.history.push_back(stored(11, "her earlier reply", core::MessageDirection::outgoing));
    request.history.push_back(stored(10, "his earlier question", core::MessageDirection::incoming));
    request.current.push_back(incoming(5, "hello"));

    const auto result = builder.build(request);
    REQUIRE(result.messages.size() == 4);
    REQUIRE(result.messages.at(0).role == "system");
    REQUIRE(result.messages.at(0).content == "you are a companion");
    REQUIRE(result.messages.at(1).role == "user");
    REQUIRE(result.messages.at(1).content == "his earlier question");
    REQUIRE(result.messages.at(2).role == "assistant");
    REQUIRE(result.messages.at(2).content == "her earlier reply");
    REQUIRE(result.messages.at(3).role == "user");
    REQUIRE(result.messages.at(3).content == "hello");
    REQUIRE(result.record.selected_message_ids == std::vector<core::MessageId>{10, 11, 5});
    REQUIRE_FALSE(result.record.recent_truncated);
    REQUIRE_FALSE(result.record.current_truncated);
    REQUIRE_FALSE(result.record.system_truncated);
}

/* The window is cut by whole messages, oldest first, at its own 2,000-token ceiling: the two newest fit, the third
   would cross it and is dropped whole — never half a message. */
TEST_CASE("brain: the stored window is cut oldest-first by whole messages and the cut is recorded", "[brain][prompt]") {
    brain::BudgetPromptBuilder builder;
    brain::PromptRequest request;
    request.system_prompt = "s";
    request.history.push_back(stored(3, text_of(2100, 'c'), core::MessageDirection::outgoing));
    request.history.push_back(stored(2, text_of(2100, 'b'), core::MessageDirection::incoming));
    request.history.push_back(stored(1, text_of(2100, 'a'), core::MessageDirection::incoming));
    request.current.push_back(incoming(4, "now"));

    const auto result = builder.build(request);
    REQUIRE(result.record.recent_truncated);
    REQUIRE(result.record.selected_message_ids == std::vector<core::MessageId>{2, 3, 4});
    REQUIRE(result.messages.size() == 4); /* system + the two that fit + current */
    REQUIRE(result.messages.at(1).content == text_of(2100, 'b'));
    REQUIRE(result.messages.at(2).content == text_of(2100, 'c'));
    REQUIRE(result.messages.at(3).content == "now");
}

/* A burst is one reply: the last message is the current one and the earlier ones are context, in order, once. */
TEST_CASE("brain: the burst's earlier messages are context and its last is current", "[brain][prompt]") {
    brain::BudgetPromptBuilder builder;
    brain::PromptRequest request;
    request.system_prompt = "s";
    request.current.push_back(incoming(1, "one"));
    request.current.push_back(incoming(2, "two"));
    request.current.push_back(incoming(3, "three"));

    const auto result = builder.build(request);
    REQUIRE(result.messages.size() == 4);
    REQUIRE(result.messages.at(1).content == "one");
    REQUIRE(result.messages.at(2).content == "two");
    REQUIRE(result.messages.at(3).content == "three");
    REQUIRE(result.record.selected_message_ids == std::vector<core::MessageId>{1, 2, 3});
}

/* The writer stores a burst as it arrives, so the window can already hold the messages the handler is answering:
   they are context from the burst, never twice in the prompt. */
TEST_CASE("brain: a burst already stored is not duplicated from the window", "[brain][prompt]") {
    brain::BudgetPromptBuilder builder;
    brain::PromptRequest request;
    request.system_prompt = "s";
    request.history.push_back(stored(3, "three", core::MessageDirection::incoming));
    request.history.push_back(stored(2, "two", core::MessageDirection::incoming));
    request.current.push_back(incoming(2, "two"));
    request.current.push_back(incoming(3, "three"));

    const auto result = builder.build(request);
    REQUIRE(result.messages.size() == 3);
    REQUIRE(result.messages.at(1).content == "two");
    REQUIRE(result.messages.at(2).content == "three");
}

TEST_CASE("brain: the fixed sections are cut at their caps and the cut is recorded", "[brain][prompt]") {
    brain::BudgetPromptBuilder builder;
    brain::PromptRequest request;
    request.system_prompt = text_of(3603);                      /* 1,201 tokens at the estimate */
    request.current.push_back(incoming(1, text_of(2403, 'z'))); /* 801 tokens */

    const auto result = builder.build(request);
    REQUIRE(result.record.system_truncated);
    REQUIRE(result.record.current_truncated);
    REQUIRE(result.messages.at(0).content.size() == 3600);
    /* The current message keeps its tail (the ask), not its head. */
    REQUIRE(result.messages.at(1).content.size() == 2400);
    REQUIRE(result.messages.at(1).content == text_of(2400, 'z'));
}
