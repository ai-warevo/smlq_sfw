/** @file test_prompt_media.cpp The provenance a stored media message is rendered with: the window's turn and the
    recall frame's line, and the typed message that is unchanged by either */

#include "brain/prompt_builder.hpp"
#include "core/storage/memory_store.hpp"

#include "prompt/budget_prompt_builder.hpp"

#include <catch2/catch_test_macros.hpp>

#include <chrono>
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

core::MemoryMessage stored(core::MessageId id, std::string text, core::MessageKind kind,
                           core::MessageDirection direction = core::MessageDirection::incoming) {
    core::MemoryMessage message;
    message.chat_id = 7;
    message.message_id = id;
    message.sender_user_id = direction == core::MessageDirection::outgoing ? 1 : 11;
    message.direction = direction;
    message.text = std::move(text);
    message.kind = kind;
    return message;
}

core::SearchHit hit(core::MessageId message_id, std::string text, core::MessageKind kind, std::int64_t unix_seconds) {
    core::SearchHit value;
    value.message = stored(message_id, std::move(text), kind);
    value.message.created_at = core::Timestamp{std::chrono::seconds{unix_seconds}};
    value.score = 0.9F;
    return value;
}

} // namespace

/* A transcript or a description is not what he typed, and the prompt says so in words: the stored turn is prefixed
   with how it arrived. A prefix and not a closing tag, so nothing in a transcript can end it early. */
TEST_CASE("brain: a stored media message reaches the prompt with its provenance", "[brain][prompt][RULE-MEMORY-05]") {
    brain::BudgetPromptBuilder builder;
    brain::PromptRequest request;
    request.system_prompt = "s";
    request.history.push_back(stored(12, "a sticker", core::MessageKind::sticker));
    request.history.push_back(stored(11, "a dog", core::MessageKind::image));
    request.history.push_back(stored(10, "a clip", core::MessageKind::video_note));
    request.history.push_back(stored(9, "his spoken words", core::MessageKind::voice));
    request.current.push_back(incoming(13, "now"));
    request.excerpts.push_back(hit(8, "an old story", core::MessageKind::voice, 1765000000));

    const auto result = builder.build(request);
    /* Persona, the excerpt section, the four window turns, the current message. */
    REQUIRE(result.messages.size() == 7);
    REQUIRE(result.messages.at(2).content == "[voice note] his spoken words");
    REQUIRE(result.messages.at(3).content == "[video note] a clip");
    REQUIRE(result.messages.at(4).content == "[photo] a dog");
    REQUIRE(result.messages.at(5).content == "[sticker] a sticker");
    REQUIRE(result.messages.at(2).role == "user");
    const auto& section = result.messages.at(1).content;
    REQUIRE(section.contains("- [2025-12-06] user: [voice note] an old story"));
    /* The current message is the turn's own field, not this builder's. */
    REQUIRE(result.messages.at(6).content == "now");
}

/* The prefix is the only difference: a typed message is rendered exactly as it was before the kind existed, in the
   window and in the recall frame alike. */
TEST_CASE("brain: a typed message's rendering is unchanged by its kind", "[brain][prompt]") {
    brain::BudgetPromptBuilder builder;
    brain::PromptRequest request;
    request.system_prompt = "s";
    request.history.push_back(stored(2, "his question", core::MessageKind::text));
    request.history.push_back(stored(1, "her answer", core::MessageKind::text, core::MessageDirection::outgoing));
    request.current.push_back(incoming(3, "now"));
    request.excerpts.push_back(hit(0, "something older", core::MessageKind::text, 1765000000));

    const auto result = builder.build(request);
    REQUIRE(result.messages.size() == 5);
    REQUIRE(result.messages.at(1).content == "Ранее в этом разговоре:\n- [2025-12-06] user: something older\n");
    /* The store answers newest first, so the window's turns are chronological: 1 then 2. */
    REQUIRE(result.messages.at(2).content == "her answer");
    REQUIRE(result.messages.at(3).content == "his question");
    REQUIRE(result.messages.at(4).content == "now");
    REQUIRE(result.record.estimated_tokens > 0);
}
