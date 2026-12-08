/** @file test_roster.cpp Unit pins for the roster and the dedup cache: the husband from construction and pinned,
    husband_user_id = 0, default deny with the allowlist following updateUser, the rebuild from scratch, the kinds
    TDLib named, and the dedup TTL and bound — each on a clock the case moves by assignment. No channel, bus or
    TDLib here: the integration cases in test_inbound_filter.cpp drive the same units through the real update path
    and assert the filter's log lines. */

#include "inbound/roster.hpp"
#include "inbound/seen_messages.hpp"

#include <catch2/catch_test_macros.hpp>

#include <chrono>
#include <cstdint>
#include <optional>
#include <string_view>

namespace {

namespace ctg = aw::smlq_sfw::channel_tg;
using aw::smlq_sfw::core::ChatId;
using aw::smlq_sfw::core::MessageId;
using aw::smlq_sfw::core::TelegramConfig;
using aw::smlq_sfw::core::UserId;
using ctg::ChatKind;
using ctg::Roster;
using ctg::SeenMessages;
using ctg::SenderKind;
using Change = Roster::ContactChange;
using Time = std::chrono::steady_clock::time_point;
using std::chrono::minutes;
using std::chrono::seconds;

constexpr auto kHusband = UserId{7};

} // namespace

TEST_CASE("roster: the husband is admitted from construction, and pinned against removal",
          "[channel_tg][unit][RULE-ACCESS-01]") {
    TelegramConfig config;
    config.husband_user_id = kHusband;
    Roster roster(config);

    /* Before any getContacts answer or updateUser: the filter is never open while contacts load. */
    REQUIRE(roster.is_admitted(kHusband));
    REQUIRE(roster.allowlist_size() == 1);
    REQUIRE_FALSE(roster.is_admitted(UserId{8}));

    /* Telegram's opinion of him changes nothing, in either direction. */
    REQUIRE(roster.apply_contact(kHusband, false) == Change::none);
    REQUIRE(roster.apply_contact(kHusband, true) == Change::none);
    REQUIRE(roster.is_admitted(kHusband));
    REQUIRE(roster.allowlist_size() == 1);
}

TEST_CASE("roster: husband_user_id = 0 pins nobody: a contact is admitted only by being named",
          "[channel_tg][unit][RULE-ACCESS-02]") {
    Roster roster(TelegramConfig{});

    REQUIRE(roster.allowlist_size() == 0);
    REQUIRE_FALSE(roster.is_admitted(UserId{0}));
    REQUIRE_FALSE(roster.is_admitted(kHusband));
    /* Nobody is pinned: id 7 is an ordinary user, admitted and removed like any contact. */
    REQUIRE(roster.apply_contact(kHusband, true) == Change::added);
    REQUIRE(roster.is_admitted(kHusband));
    REQUIRE(roster.apply_contact(kHusband, false) == Change::removed);
    REQUIRE_FALSE(roster.is_admitted(kHusband));
}

TEST_CASE("roster: default deny; a contact added or removed live is reported once per change",
          "[channel_tg][unit][RULE-ACCESS-03][RULE-ACCESS-05]") {
    TelegramConfig config;
    config.husband_user_id = kHusband;
    Roster roster(config);
    const auto contact = UserId{42};

    REQUIRE_FALSE(roster.is_admitted(contact));
    REQUIRE(roster.apply_contact(contact, true) == Change::added);
    REQUIRE(roster.is_admitted(contact));
    REQUIRE(roster.allowlist_size() == 2);
    /* A repeated report is no change: one Debug line per actual change. */
    REQUIRE(roster.apply_contact(contact, true) == Change::none);
    REQUIRE(roster.apply_contact(contact, false) == Change::removed);
    REQUIRE_FALSE(roster.is_admitted(contact));
    REQUIRE(roster.allowlist_size() == 1);
    REQUIRE(roster.apply_contact(contact, false) == Change::none);
    /* A contact's removal never touches the husband. */
    REQUIRE(roster.is_admitted(kHusband));
}

TEST_CASE("roster: a getContacts answer rebuilds the allowlist from scratch with the husband back first",
          "[channel_tg][unit][RULE-ACCESS-04]") {
    TelegramConfig config;
    config.husband_user_id = kHusband;
    Roster roster(config);
    roster.apply_contact(UserId{42}, true);
    REQUIRE(roster.is_admitted(UserId{42}));

    /* Nothing from the previous authorisation survives; the husband is in whatever the answer says. */
    roster.rebuild_contacts({UserId{43}, UserId{44}});
    REQUIRE_FALSE(roster.is_admitted(UserId{42}));
    REQUIRE(roster.is_admitted(UserId{43}));
    REQUIRE(roster.is_admitted(UserId{44}));
    REQUIRE(roster.is_admitted(kHusband));
    REQUIRE(roster.allowlist_size() == 3);

    roster.rebuild_contacts({});
    REQUIRE(roster.allowlist_size() == 1);
    REQUIRE(roster.is_admitted(kHusband));
    REQUIRE_FALSE(roster.is_admitted(UserId{43}));

    /* With no husband configured, an empty answer closes the filter completely. */
    Roster unmarried(TelegramConfig{});
    unmarried.rebuild_contacts({});
    REQUIRE(unmarried.allowlist_size() == 0);
}

TEST_CASE("roster: a chat's or sender's kind is what TDLib last said it was, and nothing until then",
          "[channel_tg][unit][RULE-CHAT-03][RULE-CHAT-04]") {
    Roster roster(TelegramConfig{});

    /* Not named yet: the filter drops rather than guess from the id. */
    REQUIRE(roster.chat_kind(ChatId{1}) == std::nullopt);
    REQUIRE(roster.sender_kind(UserId{1}) == std::nullopt);
    REQUIRE(roster.self() == UserId{0});

    roster.remember_chat(ChatId{1}, ChatKind::private_chat);
    roster.remember_user(UserId{1}, SenderKind::regular);
    REQUIRE(roster.chat_kind(ChatId{1}) == ChatKind::private_chat);
    REQUIRE(roster.sender_kind(UserId{1}) == SenderKind::regular);

    /* The latest word wins: a chat migrated to a supergroup, a user who became a bot. */
    roster.remember_chat(ChatId{1}, ChatKind::supergroup);
    roster.remember_user(UserId{1}, SenderKind::bot);
    REQUIRE(roster.chat_kind(ChatId{1}) == ChatKind::supergroup);
    REQUIRE(roster.sender_kind(UserId{1}) == SenderKind::bot);

    /* The log's vocabulary, byte for byte what the filter's drop lines name. */
    REQUIRE(ctg::kind_name(ChatKind::private_chat) == "private");
    REQUIRE(ctg::kind_name(ChatKind::basic_group) == "basicGroup");
    REQUIRE(ctg::kind_name(ChatKind::supergroup) == "supergroup");
    REQUIRE(ctg::kind_name(ChatKind::secret) == "secret");
    REQUIRE(ctg::kind_name(ChatKind::unknown) == "unknown");
    REQUIRE(ctg::kind_name(SenderKind::regular) == "regular");
    REQUIRE(ctg::kind_name(SenderKind::bot) == "bot");
    REQUIRE(ctg::kind_name(SenderKind::deleted) == "deleted");
    REQUIRE(ctg::kind_name(SenderKind::unknown) == "unknown");

    roster.set_self(UserId{99});
    REQUIRE(roster.self() == UserId{99});
}

/* Pins the numbers docs/ARCHITECTURE.md § Event Flow routes to docs/DOMAIN_RULES.md RULE-CHAT-10: "A
   (chat_id, message_id) published in the last 10 minutes (kSeenTtl, on the injected clock) is a duplicate and is
   dropped. The cache holds at most 128 entries, oldest evicted first". Change both, in one commit. */
TEST_CASE("channel_tg: the dedup cache's documented bound and TTL", "[channel_tg][unit][RULE-CHAT-10]") {
    STATIC_REQUIRE(SeenMessages::kMaxSeenMessages == 128);
    STATIC_REQUIRE(SeenMessages::kSeenTtl == minutes{10});
}

TEST_CASE("seen_messages: a pair is a duplicate for ten minutes on the clock; the 129th evicts the oldest",
          "[channel_tg][unit][RULE-CHAT-10]") {
    SeenMessages seen;
    const Time t0{seconds{1000}};
    const auto chat = ChatId{5};

    /* A pure lookup: nothing is remembered by asking, and another id or chat never was in it. */
    REQUIRE_FALSE(seen.contains(chat, MessageId{1}, t0));
    REQUIRE_FALSE(seen.contains(chat, MessageId{1}, t0));

    seen.record(chat, MessageId{1}, t0);
    REQUIRE(seen.contains(chat, MessageId{1}, t0));
    REQUIRE(seen.contains(chat, MessageId{1}, t0 + minutes{10} - seconds{1}));
    REQUIRE_FALSE(seen.contains(chat, MessageId{1}, t0 + minutes{10}));
    REQUIRE_FALSE(seen.contains(chat, MessageId{2}, t0));
    REQUIRE_FALSE(seen.contains(ChatId{6}, MessageId{1}, t0));

    /* The bound: 128 entries, then the oldest goes — never the smallest key, which the newcomer here is. */
    seen = SeenMessages{};
    for (std::int64_t id = 1000; id < 1000 + static_cast<std::int64_t>(SeenMessages::kMaxSeenMessages); ++id) {
        seen.record(chat, MessageId{id}, t0);
    }
    REQUIRE(seen.contains(chat, MessageId{1000}, t0));
    seen.record(chat, MessageId{500}, t0);
    REQUIRE_FALSE(seen.contains(chat, MessageId{1000}, t0));
    REQUIRE(seen.contains(chat, MessageId{1001}, t0));
    REQUIRE(seen.contains(chat, MessageId{1127}, t0));
    REQUIRE(seen.contains(chat, MessageId{500}, t0));
}
