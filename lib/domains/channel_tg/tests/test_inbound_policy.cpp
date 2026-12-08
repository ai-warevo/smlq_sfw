/** @file test_inbound_policy.cpp Unit pins for the inbound policy: the twelve drop reasons in the filter's fixed
    order, each reached by facts that pass every earlier check and fail exactly one, plus the strict backlog
    comparison. No TDLib, channel, bus or clock here: test_inbound_filter.cpp drives the same decide() through the
    real update path and asserts the log lines. */

#include "inbound/inbound_policy.hpp"

#include <catch2/catch_test_macros.hpp>

#include <array>
#include <cstddef>
#include <cstdint>
#include <optional>
#include <ranges>

namespace {

namespace ctg = aw::smlq_sfw::channel_tg;
using ctg::ChatKind;
using ctg::decide;
using ctg::DropReason;
using ctg::InboundFacts;
using ctg::SenderKind;

constexpr std::int64_t kBoundary = 1000;

/* The message that passes every check: a text from the admitted husband in a private chat, dated at the boundary,
   never seen. */
InboundFacts passing_facts() {
    return {.is_outgoing = false,
            .is_self = false,
            .chat_kind = ChatKind::private_chat,
            .user_sender = true,
            .sender_kind = SenderKind::regular,
            .admitted = true,
            .has_text = true,
            .backlog_boundary = kBoundary,
            .date = kBoundary,
            .duplicate = false};
}

/* One way to break the facts per check, in the filter's order: each breaks exactly one check. Two pairs write one
   field (chat_kind: chat_unknown / not_private; sender_kind: sender_unknown / not_regular), which the order
   section below accounts for. */
struct Break {
    DropReason reason;
    void (*break_it)(InboundFacts&);
};

constexpr std::array kBreaks{
    Break{DropReason::outgoing, [](InboundFacts& f) { f.is_outgoing = true; }},
    Break{DropReason::self_sent, [](InboundFacts& f) { f.is_self = true; }},
    Break{DropReason::chat_unknown, [](InboundFacts& f) { f.chat_kind = std::nullopt; }},
    Break{DropReason::not_private, [](InboundFacts& f) { f.chat_kind = ChatKind::secret; }},
    Break{DropReason::non_user_sender, [](InboundFacts& f) { f.user_sender = false; }},
    Break{DropReason::sender_unknown, [](InboundFacts& f) { f.sender_kind = std::nullopt; }},
    Break{DropReason::not_regular, [](InboundFacts& f) { f.sender_kind = SenderKind::bot; }},
    Break{DropReason::not_admitted, [](InboundFacts& f) { f.admitted = false; }},
    Break{DropReason::non_text, [](InboundFacts& f) { f.has_text = false; }},
    Break{DropReason::before_ready, [](InboundFacts& f) { f.backlog_boundary = std::nullopt; }},
    Break{DropReason::backlog, [](InboundFacts& f) { --f.date; }},
    Break{DropReason::duplicate, [](InboundFacts& f) { f.duplicate = true; }},
};
static_assert(kBreaks.size() == 12);

/* The passing facts with the one check that names `reason` broken. */
InboundFacts broken(DropReason reason) {
    auto facts = passing_facts();
    for (const auto& b : kBreaks) {
        if (b.reason == reason) b.break_it(facts);
    }
    return facts;
}

} // namespace

TEST_CASE("inbound_policy: the first failing check names the drop, in the filter's fixed order",
          "[channel_tg][unit][RULE-CHAT-01][RULE-CHAT-02][RULE-CHAT-03][RULE-CHAT-04][RULE-CHAT-05][RULE-CHAT-06]"
          "[RULE-CHAT-09][RULE-CHAT-10]") {
    SECTION("every check passes: nothing to drop") {
        CHECK(decide(passing_facts()) == std::nullopt);
    }
    SECTION("outgoing") {
        CHECK(decide(broken(DropReason::outgoing)) == DropReason::outgoing);
    }
    SECTION("self-sent") {
        CHECK(decide(broken(DropReason::self_sent)) == DropReason::self_sent);
    }
    SECTION("chat unknown") {
        CHECK(decide(broken(DropReason::chat_unknown)) == DropReason::chat_unknown);
    }
    SECTION("not a private chat") {
        CHECK(decide(broken(DropReason::not_private)) == DropReason::not_private);
    }
    SECTION("non-user sender") {
        CHECK(decide(broken(DropReason::non_user_sender)) == DropReason::non_user_sender);
    }
    SECTION("sender unknown") {
        CHECK(decide(broken(DropReason::sender_unknown)) == DropReason::sender_unknown);
    }
    SECTION("not a regular user") {
        CHECK(decide(broken(DropReason::not_regular)) == DropReason::not_regular);
    }
    SECTION("not admitted") {
        CHECK(decide(broken(DropReason::not_admitted)) == DropReason::not_admitted);
    }
    SECTION("non-text") {
        CHECK(decide(broken(DropReason::non_text)) == DropReason::non_text);
    }
    SECTION("backlog before the session was ready") {
        CHECK(decide(broken(DropReason::before_ready)) == DropReason::before_ready);
    }
    SECTION("backlog") {
        CHECK(decide(broken(DropReason::backlog)) == DropReason::backlog);
    }
    SECTION("duplicate") {
        CHECK(decide(broken(DropReason::duplicate)) == DropReason::duplicate);
    }

    /* Break a whole tail of checks at once — last-first, so that where two checks read one field (chat_unknown and
       not_private read chat_kind, sender_unknown and not_regular read sender_kind) the first broken check's value is
       the one that stands — and the earliest broken check is the reason, whatever fails after it. */
    SECTION("the first failing check wins, whatever fails after it") {
        std::size_t broken = 0;
        for (const auto& first : kBreaks) {
            ++broken;
            auto facts = passing_facts();
            for (const auto& later : std::views::reverse(kBreaks)) {
                if (&later >= &first) later.break_it(facts);
            }
            INFO(broken << " checks fail; the first one decides");
            CHECK(decide(facts) == first.reason);
        }
    }
}

TEST_CASE("inbound_policy: a message dated at the boundary passes and one a second before is backlog",
          "[channel_tg][unit][RULE-CHAT-08]") {
    auto facts = passing_facts();
    const auto boundary = kBoundary - ctg::kBacklogToleranceSec;

    facts.date = boundary;
    CHECK(decide(facts) == std::nullopt);

    facts.date = boundary - 1;
    CHECK(decide(facts) == DropReason::backlog);

    facts.date = boundary + 3600;
    CHECK(decide(facts) == std::nullopt);
}
