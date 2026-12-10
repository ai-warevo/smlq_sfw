/** @file mood_store_test.cpp the mood half of the store: one row per chat, the round trip and a row this store did
    not write */

#include "storage/memory_store_factory.hpp"

#include "testing.hpp"

#include <catch2/catch_test_macros.hpp>
#include <fmt/core.h>

#include <sqlite3.h>

#include <cstdint>
#include <filesystem>
#include <optional>
#include <string>
#include <string_view>

namespace core = aw::smlq_sfw::core;
namespace storage = aw::smlq_sfw::infra::storage;
namespace testing = aw::smlq_sfw::infra::storage::testing;

namespace {

/* One case's database in its own directory under TMPDIR, removed when the case ends: the factory restricts the
   parent to its owner, so it is never the shared /tmp. */
class ScratchStore {
public:
    explicit ScratchStore(std::string name)
        : root_(std::filesystem::temp_directory_path() / ("smlq_mood_" + std::move(name))) {
        std::error_code error;
        std::filesystem::remove_all(root_, error);
        std::filesystem::create_directories(root_, error);
        REQUIRE(!error);
    }
    ~ScratchStore() {
        std::error_code error;
        std::filesystem::remove_all(root_, error);
    }
    ScratchStore(const ScratchStore&) = delete;
    ScratchStore& operator=(const ScratchStore&) = delete;

    [[nodiscard]] std::string path() const { return (root_ / "state.sqlite3").string(); }

private:
    std::filesystem::path root_;
};

int count_rows(sqlite3* db, std::string_view table) {
    const auto sql = fmt::format("SELECT count(*) FROM {}", table);
    sqlite3_stmt* stmt = nullptr;
    REQUIRE(sqlite3_prepare_v2(db, sql.c_str(), -1, &stmt, nullptr) == SQLITE_OK);
    REQUIRE(sqlite3_step(stmt) == SQLITE_ROW);
    const int count = sqlite3_column_int(stmt, 0);
    sqlite3_finalize(stmt);
    return count;
}

core::MoodRecord mood(core::ChatId chat_id, double valence, double arousal, double energy, std::int64_t updated_at) {
    return core::MoodRecord{.chat_id = chat_id,
                            .valence = valence,
                            .arousal = arousal,
                            .energy = energy,
                            .updated_at = testing::at(updated_at)};
}

} // namespace

/* One row per chat, and a write replaces it: the chat id is the key, so the engine's next step finds the state the
   previous one left, and two chats never see each other's row. */
TEST_CASE("storage: a mood row round-trips per chat and a second write replaces it", "[storage]") {
    ScratchStore scratch{"round-trip"};
    auto telemetry = std::make_shared<testing::RecordingTelemetry>();
    auto store = storage::create_memory_store(scratch.path(), telemetry);
    REQUIRE(store);

    auto none = (*store)->mood_state(testing::trace(), 7).result();
    REQUIRE(none);
    REQUIRE_FALSE(none->has_value());

    REQUIRE((*store)->save_mood_state(testing::trace(), mood(7, -0.5, 0.25, 0.75, 1765000000)).result().has_value());
    REQUIRE((*store)->save_mood_state(testing::trace(), mood(9, 0.25, 0.5, 0.5, 1765000100)).result().has_value());

    auto loaded = (*store)->mood_state(testing::trace(), 7).result();
    REQUIRE(loaded);
    REQUIRE(loaded->has_value());
    // NOLINTNEXTLINE(bugprone-unchecked-optional-access) — both REQUIREs above are the check; Catch2's macro is opaque
    const auto& row = loaded->value();
    REQUIRE(row.chat_id == 7);
    REQUIRE(row.valence == -0.5);
    REQUIRE(row.arousal == 0.25);
    REQUIRE(row.energy == 0.75);
    REQUIRE(row.updated_at == testing::at(1765000000));

    /* The same chat again: the columns move together with the instant, and no second row appears. */
    REQUIRE((*store)->save_mood_state(testing::trace(), mood(7, 0.5, 0.0, 1.0, 1765100000)).result().has_value());
    auto replaced = (*store)->mood_state(testing::trace(), 7).result();
    REQUIRE(replaced);
    REQUIRE(replaced->has_value());
    // NOLINTNEXTLINE(bugprone-unchecked-optional-access) — both REQUIREs above are the check; Catch2's macro is opaque
    const auto& moved = replaced->value();
    REQUIRE(moved.valence == 0.5);
    REQUIRE(moved.arousal == 0.0);
    REQUIRE(moved.energy == 1.0);
    REQUIRE(moved.updated_at == testing::at(1765100000));

    /* The other chat is untouched by either write of chat 7. */
    auto other = (*store)->mood_state(testing::trace(), 9).result();
    REQUIRE(other);
    REQUIRE(other->has_value());
    // NOLINTNEXTLINE(bugprone-unchecked-optional-access) — both REQUIREs above are the check; Catch2's macro is opaque
    REQUIRE(other->value().valence == 0.25);

    REQUIRE(telemetry->saves_ok.load() == 3);
    REQUIRE(telemetry->reads_ok.load() == 4);

    sqlite3* raw = testing::open_raw(scratch.path());
    REQUIRE(count_rows(raw, "mood_state") == 2);
    sqlite3_close(raw);
}

/* An instant this store did not write is a schema error, never a row the engine would measure time from. */
TEST_CASE("storage: a mood row this store did not write is a schema error", "[storage]") {
    ScratchStore scratch{"bad-row"};
    auto store = storage::create_memory_store(scratch.path(), std::make_shared<testing::RecordingTelemetry>());
    REQUIRE(store);
    sqlite3* raw = testing::open_raw(scratch.path());
    testing::exec_raw(raw, "INSERT INTO mood_state (chat_id, valence, arousal, energy, updated_at) "
                           "VALUES (7, 0.5, 0.5, 0.5, 'yesterday')");
    sqlite3_close(raw);

    auto loaded = (*store)->mood_state(testing::trace(), 7).result();
    REQUIRE_FALSE(loaded);
    CHECK(loaded.error().code == core::ErrorCode::memory_schema_error);
}
