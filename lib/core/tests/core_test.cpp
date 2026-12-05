#include "core/channel/message.hpp"
#include "core/error.hpp"
#include "core/events/envelope.hpp"
#include "core/llm/illm_client.hpp"
#include "core/storage/imemory_store.hpp"
#include "core/types.hpp"

#include <catch2/catch_test_macros.hpp>

#include <array>
#include <cstddef>
#include <cstdint>
#include <string_view>
#include <type_traits>
#include <utility>

namespace aw::smlq_sfw::core {

TEST_CASE("core: types compile", "[core]") {
    ChatId chat = 123;
    MessageId msg = 456;
    UserId user = 789;
    TraceId trace = "0123456789abcdef";

    REQUIRE(chat == 123);
    REQUIRE(msg == 456);
    REQUIRE(user == 789);
    REQUIRE(trace.length() == 16);
}

TEST_CASE("core: error codes have names", "[core]") {
    Error err(ErrorCode::channel_auth_fail, "auth failed", "0123456789abcdef");
    REQUIRE(err.code_name() == "channel_auth_fail");
}

TEST_CASE("core: every error code has a stable name", "[core]") {
    const std::array<std::pair<ErrorCode, std::string_view>, 17> table{{
        {ErrorCode::success, "success"},
        {ErrorCode::channel_auth_fail, "channel_auth_fail"},
        {ErrorCode::channel_connection_fail, "channel_connection_fail"},
        {ErrorCode::channel_filter_rejected, "channel_filter_rejected"},
        {ErrorCode::channel_rate_limit, "channel_rate_limit"},
        {ErrorCode::channel_send_fail, "channel_send_fail"},
        {ErrorCode::bus_handler_fail, "bus_handler_fail"},
        {ErrorCode::bus_publish_fail, "bus_publish_fail"},
        {ErrorCode::llm_unavailable, "llm_unavailable"},
        {ErrorCode::llm_timeout, "llm_timeout"},
        {ErrorCode::llm_invalid_response, "llm_invalid_response"},
        {ErrorCode::storage_unavailable, "storage_unavailable"},
        {ErrorCode::storage_query_fail, "storage_query_fail"},
        {ErrorCode::brain_processing_fail, "brain_processing_fail"},
        {ErrorCode::config_read_fail, "config_read_fail"},
        {ErrorCode::config_parse_fail, "config_parse_fail"},
        {ErrorCode::config_invalid, "config_invalid"},
    }};
    for (const auto& [code, name] : table) {
        REQUIRE(Error(code, "m").code_name() == name);
    }
}

TEST_CASE("core: unknown error code maps to 'unknown'", "[core]") {
    /* Value read at runtime so the analyzer does not flag a constant out-of-range enum cast. */
    volatile std::uint16_t raw = 9999;
    REQUIRE(Error(static_cast<ErrorCode>(static_cast<std::uint16_t>(raw)), "m").code_name() == "unknown");
}

TEST_CASE("core: Error keeps message and trace id", "[core]") {
    Error with_trace(ErrorCode::llm_timeout, "slow", "0123456789abcdef");
    REQUIRE(with_trace.message == "slow");
    REQUIRE(with_trace.trace_id == "0123456789abcdef");
    REQUIRE(Error(ErrorCode::success, "ok").trace_id.empty());
    /* The failure carries the same trace type as the event it belongs to, so it can be handed back unchanged. */
    STATIC_REQUIRE(std::same_as<decltype(Error::trace_id), TraceId>);
}

/* The discriminators a feature branches on are enums, not strings (AGENTS.md: no raw strings at boundaries).
   Their values are part of the contract — the LLM schema's "none"/"image"/"voice", the channel's media kinds —
   so a rename is a deliberate change caught here, not a silent miss in a distant switch. */
TEST_CASE("core: message, memory and LLM discriminators are enums with their documented values", "[core][types]") {
    using channel::Attachment;
    using channel::MediaKind;
    using llm::Action;
    using llm::ActionKind;
    using llm::GenerateResponse;
    using storage::ConversationMessage;
    using storage::MessageDirection;

    REQUIRE(std::uint8_t(MediaKind::photo) == 1);
    REQUIRE(std::uint8_t(MediaKind::voice) == 2);
    REQUIRE(Attachment{}.kind == MediaKind::unknown); /* an attachment is untyped until a channel says otherwise */

    REQUIRE(MessageDirection::in != MessageDirection::out);
    REQUIRE(ConversationMessage{}.direction == MessageDirection::in);

    REQUIRE(Action{}.kind == ActionKind::none);
    REQUIRE_FALSE(Action{}.prompt.has_value());
    REQUIRE(GenerateResponse{}.actions.empty());
}

/* What the concept rejects, as far as every toolchain enforces it. The member check is unconditional. The
   position check runs only for a standard-layout message (envelope.hpp), which excludes any struct holding
   TraceId on MSVC Debug — so `Shifted` is asserted under exactly the concept's own condition, and a toolchain
   where it is standard-layout must reject it. */
TEST_CASE("core: HasTraceFirst rejects a message without a usable leading trace_id", "[core][events]") {
    struct Shifted {
        std::int64_t before{};
        TraceId trace_id;
    };
    struct Missing {
        std::string text;
    };
    struct WrongType {
        std::int64_t trace_id{};
    };
    struct Accessor {
        TraceId trace_id_;
        [[nodiscard]] const TraceId& trace_id() const { return trace_id_; }
    };

    STATIC_REQUIRE_FALSE(events::HasTraceFirst<Missing>);
    STATIC_REQUIRE_FALSE(events::HasTraceFirst<WrongType>);
    STATIC_REQUIRE_FALSE(events::HasTraceFirst<Accessor>);
    STATIC_REQUIRE(events::HasTraceFirst<Shifted> == !std::is_standard_layout_v<Shifted>);
}

} // namespace aw::smlq_sfw::core
