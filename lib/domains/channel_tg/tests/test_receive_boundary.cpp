/** @file test_receive_boundary.cpp The receive loop's exception boundary: a publish the bus refuses is logged and
    the next update is still processed, and telegram.receive_failure_limit failures in a row end the channel. */

#include "channel_fixture.hpp"

#include "core/events/channel.hpp"

#include <catch2/catch_test_macros.hpp>
#include <td/telegram/td_api.h>
#include <td/telegram/td_api.hpp>
#include <fmt/core.h>

#include <chrono>
#include <memory>
#include <string>
#include <string_view>
#include <vector>

namespace td_api = td::td_api;
namespace testing = aw::smlq_sfw::channel_tg::testing;
using aw::smlq_sfw::core::ErrorCode;
using aw::smlq_sfw::core::channel::MessageReceivedEvent;

namespace {

/* The fixture's names, as declarations: the lint forbids a using-directive and the header's namespace keeps them
   out of every other includer. */
using channel_tg_test::Fixture;
using channel_tg_test::kChat;
using channel_tg_test::kHusband;
using channel_tg_test::LogCapture;
using channel_tg_test::no_console;
using channel_tg_test::receive_limit_config;

/* The receive loop is its own exception boundary: what the bus refuses must not end the loop, and what the loop
   cannot get through telegram.receive_failure_limit times in a row must end the channel. RefusingBus stands in for a
   transport that cannot carry MessageReceivedEvent; every other event, the terminal one included, still reaches its
   subscriber. */
TEST_CASE("channel_tg: a publish the bus refuses is logged and the next update is still processed",
          "[channel_tg][receive]") {
    LogCapture logs;
    auto bus = std::make_shared<testing::RefusingBus>();
    Fixture f{receive_limit_config(3),      no_console(), [](const std::string&) -> int { return 0; }, false,
              std::chrono::milliseconds{0}, bus};
    f.authorize();

    auto kind = testing::RefusingBus::Refusal::logic_error;
    std::string_view cause = "publish refused by the test";
    SECTION("a std::exception is named") {}
    SECTION("an exception that is not a std::exception is named as such") {
        kind = testing::RefusingBus::Refusal::unknown;
        cause = "unknown exception";
    }

    bus->refuse<MessageReceivedEvent>(kind);
    f.feed(f.make_msg(kChat, kHusband, "one"));
    f.feed(f.make_msg(kChat, kHusband, "two"));
    /* Both went through the handler up to the publish — the read receipt precedes it — and neither reached the bus. */
    REQUIRE(f.count_sent(td_api::viewMessages::ID) == 2);
    REQUIRE(f.published().empty());
    const auto first = logs.line_containing(spdlog::level::err, "failure 1/3");
    REQUIRE(first.contains("channel_tg: receive iteration failed"));
    REQUIRE(first.contains("error_code=201 (bus_publish_fail)"));
    REQUIRE(first.contains(fmt::format("req=0 object_id={}", td_api::updateNewMessage::ID)));
    REQUIRE(first.contains(cause));
    REQUIRE_FALSE(logs.line_containing(spdlog::level::err, "failure 2/3").empty());
    REQUIRE(f.reported_errors().empty());

    /* Repaired: the next update is published like any other... */
    bus->allow();
    f.feed(f.make_msg(kChat, kHusband, "three"));
    REQUIRE(f.published().size() == 1);
    REQUIRE(f.published().at(0).message.text == "three");
    /* ...and the streak starts over: the next refusal is 1/3 again, not the terminal 3/3. */
    bus->refuse<MessageReceivedEvent>(kind);
    f.feed(f.make_msg(kChat, kHusband, "four"));
    const auto failures =
        logs.lines() |
        std::views::filter([](const std::string& l) { return l.contains("channel_tg: receive iteration failed"); }) |
        std::ranges::to<std::vector>();
    REQUIRE(failures.size() == 3);
    REQUIRE(failures.back().contains("failure 1/3"));
    REQUIRE(f.reported_errors().empty());
}

TEST_CASE("channel_tg: receive_failure_limit failures in a row are terminal, once",
          "[channel_tg][terminal][receive][E2E-CLI-06]") {
    LogCapture logs;
    auto bus = std::make_shared<testing::RefusingBus>();
    Fixture f{receive_limit_config(2),      no_console(), [](const std::string&) -> int { return 0; }, false,
              std::chrono::milliseconds{0}, bus};
    f.authorize();
    bus->refuse<MessageReceivedEvent>(testing::RefusingBus::Refusal::logic_error);
    f.feed(f.make_msg(kChat, kHusband, "one"));
    REQUIRE(f.reported_errors().empty());

    /* The second failure in a row is the limit: the channel is terminal, exactly once, under the logged code. */
    f.feed(f.make_msg(kChat, kHusband, "two"));
    REQUIRE(f.reported_errors().size() == 1);
    REQUIRE(f.reported_errors().at(0).code == ErrorCode::bus_publish_fail);
    REQUIRE(f.reported_errors().at(0).message.contains("2 receive iterations in a row failed"));
    REQUIRE(logs.line_containing(spdlog::level::critical, "terminal state").contains("bus_publish_fail"));
    REQUIRE(f.published().empty());

    /* Past the limit the loop still serves the root's stop(): a later failure is logged, never reported twice. */
    f.feed(f.make_msg(kChat, kHusband, "three"));
    REQUIRE_FALSE(logs.line_containing(spdlog::level::err, "failure 3/2").empty());
    REQUIRE(f.reported_errors().size() == 1);
}

} // namespace
