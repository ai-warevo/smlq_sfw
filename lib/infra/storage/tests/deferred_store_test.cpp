/** @file deferred_store_test.cpp the queue's round trip, its unique key, the due read, the batch remove and the
    migration that adds its table and index */

#include "storage/deferred_turn_store.hpp"

#include "migrator.hpp"

#include "core/trace_id.hpp"

#include "testing.hpp"

#include <catch2/catch_test_macros.hpp>
#include <fmt/core.h>

#include <sqlite3.h>

#include <chrono>
#include <cstddef>
#include <cstdint>
#include <filesystem>
#include <memory>
#include <string>
#include <string_view>
#include <utility>
#include <vector>

namespace core = aw::smlq_sfw::core;
namespace storage = aw::smlq_sfw::infra::storage;
namespace testing = aw::smlq_sfw::infra::storage::testing;

namespace {

/* A scratch database that removes itself: one directory per case under TMPDIR, so the owner-only directory the
   factory creates is the case's own, never the shared /tmp. */
class ScratchDatabase {
public:
    explicit ScratchDatabase(std::string name = "default")
        : root_(std::filesystem::temp_directory_path() / ("smlq_deferred_" + std::move(name))) {
        std::error_code error;
        std::filesystem::remove_all(root_, error);
        std::filesystem::create_directories(root_, error);
        REQUIRE(!error);
    }
    ~ScratchDatabase() {
        std::error_code error;
        std::filesystem::remove_all(root_, error);
    }
    ScratchDatabase(const ScratchDatabase&) = delete;
    ScratchDatabase& operator=(const ScratchDatabase&) = delete;

    [[nodiscard]] std::string path() const { return (root_ / "state.sqlite3").string(); }

private:
    std::filesystem::path root_;
};

/* One stored message: the sender is the same for every case, and the trace is the gate's. */
core::DeferredTurn row(core::ChatId chat, core::MessageId id, std::int64_t received_seconds, std::int64_t due_seconds) {
    core::DeferredTurn turn;
    turn.chat_id = chat;
    turn.message_id = id;
    turn.sender_user_id = 11;
    turn.trace_id = testing::trace();
    turn.text = fmt::format("m{}", id);
    turn.received_at = testing::at(received_seconds);
    turn.due_at = testing::at(due_seconds);
    turn.created_at = testing::at(received_seconds + 1);
    return turn;
}

sqlite3* open_raw(const std::string& path) {
    sqlite3* db = nullptr;
    REQUIRE(sqlite3_open(path.c_str(), &db) == SQLITE_OK);
    return db;
}

void exec_raw(sqlite3* db, const char* sql) {
    REQUIRE(sqlite3_exec(db, sql, nullptr, nullptr, nullptr) == SQLITE_OK);
}

int object_count(sqlite3* db, std::string_view kind, std::string_view name) {
    sqlite3_stmt* stmt = nullptr;
    REQUIRE(sqlite3_prepare_v2(db, "SELECT count(*) FROM sqlite_master WHERE type = ? AND name = ?", -1, &stmt,
                               nullptr) == SQLITE_OK);
    REQUIRE(sqlite3_bind_text(stmt, 1, kind.data(), static_cast<int>(kind.size()), SQLITE_TRANSIENT) == SQLITE_OK);
    REQUIRE(sqlite3_bind_text(stmt, 2, name.data(), static_cast<int>(name.size()), SQLITE_TRANSIENT) == SQLITE_OK);
    REQUIRE(sqlite3_step(stmt) == SQLITE_ROW);
    const int count = sqlite3_column_int(stmt, 0);
    sqlite3_finalize(stmt);
    return count;
}

} // namespace

TEST_CASE("storage: a deferred turn round-trips, and the message id is the row", "[storage][deferred]") {
    ScratchDatabase scratch{"roundtrip"};
    auto telemetry = std::make_shared<testing::RecordingTelemetry>();
    auto store = storage::create_deferred_turn_store(scratch.path(), telemetry);
    REQUIRE(store);

    /* Nothing is due before the message's own due time. */
    REQUIRE(((*store)->pending(testing::trace())).result() == 0);
    REQUIRE((*store)->save(testing::trace(), row(7, 10, 1'765'000'000, 1'765'030'000)).result());
    REQUIRE(((*store)->due(testing::trace(), testing::at(1'765'029'999))).result()->empty());
    auto due = (*store)->due(testing::trace(), testing::at(1'765'030'000)).result();
    REQUIRE(due);
    REQUIRE(due->size() == 1);
    REQUIRE(due->at(0).chat_id == 7);
    REQUIRE(due->at(0).message_id == 10);
    REQUIRE(due->at(0).sender_user_id == 11);
    REQUIRE(due->at(0).text == "m10");
    REQUIRE(due->at(0).trace_id == testing::trace());
    REQUIRE(due->at(0).received_at == testing::at(1'765'000'000));
    REQUIRE(due->at(0).due_at == testing::at(1'765'030'000));
    REQUIRE(due->at(0).created_at == testing::at(1'765'000'001));
    REQUIRE(((*store)->pending(testing::trace())).result() == 1);

    /* A second process sees the row, and a redelivery of the same message is that row: the first write wins, so the
       due time the answer was scheduled for cannot be moved. */
    auto reopened = storage::create_deferred_turn_store(scratch.path(), telemetry);
    REQUIRE(reopened);
    REQUIRE((*reopened)->save(testing::trace(), row(7, 10, 1'765'000'500, 1'765'100'000)).result());
    auto again = (*reopened)->due(testing::trace(), testing::at(1'765'030'000)).result();
    REQUIRE(again);
    REQUIRE(again->size() == 1);
    REQUIRE(again->at(0).text == "m10");
    REQUIRE(again->at(0).due_at == testing::at(1'765'030'000));
    REQUIRE(((*reopened)->pending(testing::trace())).result() == 1);
}

TEST_CASE("storage: the due read is per chat and oldest first, and the batch remove is one transaction",
          "[storage][deferred]") {
    ScratchDatabase scratch{"batch"};
    auto telemetry = std::make_shared<testing::RecordingTelemetry>();
    auto store = storage::create_deferred_turn_store(scratch.path(), telemetry);
    REQUIRE(store);

    /* Two chats, three rows due and one still in the future; the read groups by chat and orders a chat's rows by
       receipt, not by the order they were written. */
    REQUIRE((*store)->save(testing::trace(), row(9, 31, 1'765'000'300, 1'765'030'000)).result());
    REQUIRE((*store)->save(testing::trace(), row(7, 12, 1'765'000'200, 1'765'030'000)).result());
    REQUIRE((*store)->save(testing::trace(), row(9, 30, 1'765'000'100, 1'765'030'000)).result());
    REQUIRE((*store)->save(testing::trace(), row(7, 13, 1'765'000'400, 1'765'090'000)).result());
    auto due = (*store)->due(testing::trace(), testing::at(1'765'030'000)).result();
    REQUIRE(due);
    REQUIRE(due->size() == 3);
    REQUIRE(due->at(0).chat_id == 7);
    REQUIRE(due->at(0).message_id == 12);
    REQUIRE(due->at(1).chat_id == 9);
    REQUIRE(due->at(1).message_id == 30);
    REQUIRE(due->at(2).message_id == 31);

    /* What the tick drops is what it deletes: the batch is one call, and the count is the rows that went. */
    REQUIRE((*store)->remove(testing::trace(), {due->at(0), due->at(1)}).result() == 2);
    REQUIRE(((*store)->pending(testing::trace())).result() == 2);
    auto left = (*store)->due(testing::trace(), testing::at(1'765'030'000)).result();
    REQUIRE(left);
    REQUIRE(left->size() == 1);
    REQUIRE(left->at(0).message_id == 31);

    /* The empty batch is not a transaction and not an error. */
    REQUIRE((*store)->remove(testing::trace(), {}).result() == 0);
}

TEST_CASE("storage: the deferred queue's table and index are what its migration adds and its down removes",
          "[storage][deferred]") {
    ScratchDatabase scratch{"migration"};
    sqlite3* raw = open_raw(scratch.path());
    REQUIRE(storage::migrate(raw));
    REQUIRE(object_count(raw, "table", "deferred_turns") == 1);
    REQUIRE(object_count(raw, "index", "deferred_turns_due_idx") == 1);

    /* The down is the exact inverse: back to the version before the step that adds it — 8, since the deferred queue is
       migration 9 — and the table and its index are gone. A later phase appends its own file and never renumbers this
       one, so the number here is the step's and not "the newest minus one". */
    REQUIRE(storage::rollback_to(raw, 8));
    CHECK(object_count(raw, "table", "deferred_turns") == 0);
    CHECK(object_count(raw, "index", "deferred_turns_due_idx") == 0);
    REQUIRE(storage::migrate(raw));
    REQUIRE(object_count(raw, "table", "deferred_turns") == 1);
    sqlite3_close(raw);
}

TEST_CASE("storage: a queue the store cannot read is deferred_turn_store_failed", "[storage][deferred]") {
    ScratchDatabase scratch{"failure"};
    auto telemetry = std::make_shared<testing::RecordingTelemetry>();
    auto store = storage::create_deferred_turn_store(scratch.path(), telemetry);
    REQUIRE(store);

    /* Another connection drops the table under the open store: the read fails with the queue's own code, which is the
       one the sleep gate and the tick know how to fall back from. */
    sqlite3* raw = open_raw(scratch.path());
    exec_raw(raw, "DROP TABLE deferred_turns");
    sqlite3_close(raw);

    auto due = (*store)->due(testing::trace(), testing::at(1'765'030'000)).result();
    REQUIRE_FALSE(due);
    CHECK(due.error().code == core::ErrorCode::deferred_turn_store_failed);
    CHECK(due.error().code_name() == "deferred_turn_store_failed");
}
