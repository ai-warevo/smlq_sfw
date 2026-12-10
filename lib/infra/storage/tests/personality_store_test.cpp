/** @file personality_store_test.cpp the personality half of the store: the newest version with its examples, the
    append-only transaction and a row this store did not write */

#include "storage/memory_store_factory.hpp"

#include "testing.hpp"

#include <catch2/catch_test_macros.hpp>
#include <fmt/core.h>

#include <sqlite3.h>

#include <atomic>
#include <cstdint>
#include <expected>
#include <filesystem>
#include <optional>
#include <string>
#include <string_view>
#include <utility>
#include <vector>

namespace core = aw::smlq_sfw::core;
namespace storage = aw::smlq_sfw::infra::storage;
namespace testing = aw::smlq_sfw::infra::storage::testing;

namespace {

/* One case's database in its own directory under TMPDIR, removed when the case ends: the factory restricts the
   parent to its owner, so it is never the shared /tmp. */
class ScratchStore {
public:
    explicit ScratchStore(std::string name)
        : root_(std::filesystem::temp_directory_path() / ("smlq_personality_" + std::move(name))) {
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

core::ProfileVersion version(std::int64_t number, std::string prompt, std::int64_t approved_at) {
    return core::ProfileVersion{
        .version = number, .system_prompt = std::move(prompt), .approved_at = testing::at(approved_at)};
}

std::vector<core::StyleExample> examples(std::vector<std::string> texts) {
    std::vector<core::StyleExample> rows;
    rows.reserve(texts.size());
    for (auto& text : texts)
        rows.push_back(core::StyleExample{.text = std::move(text), .mood = {}});
    return rows;
}

} // namespace

/* The profile is append-only: the newest version is the one a read answers, and every earlier version stays. */
TEST_CASE("storage: the newest approved profile is the one a read answers, with its examples", "[storage]") {
    ScratchStore scratch{"profile"};
    auto telemetry = std::make_shared<testing::RecordingTelemetry>();
    auto store = storage::create_memory_store(scratch.path(), telemetry);
    REQUIRE(store);

    auto none = (*store)->current_personality(testing::trace()).result();
    REQUIRE(none);
    REQUIRE_FALSE(none->has_value());

    REQUIRE((*store)
                ->save_personality_profile(testing::trace(), version(1, "Ты — Саманта.", 1765000000),
                                           examples({"пример раз", "пример два"}))
                .result()
                .has_value());
    REQUIRE((*store)
                ->save_personality_profile(testing::trace(), version(2, "Ты — Саманта, другая.", 1765100000),
                                           examples({"пример три"}))
                .result()
                .has_value());

    auto current = (*store)->current_personality(testing::trace()).result();
    REQUIRE(current);
    REQUIRE(current->has_value());
    // NOLINTNEXTLINE(bugprone-unchecked-optional-access) — both REQUIREs above are the check; Catch2's macro is opaque
    const auto& loaded = current->value();
    REQUIRE(loaded.version.version == 2);
    REQUIRE(loaded.version.system_prompt == "Ты — Саманта, другая.");
    REQUIRE(loaded.version.approved_at == testing::at(1765100000));
    REQUIRE(loaded.examples.size() == 1);
    REQUIRE(loaded.examples.at(0).text == "пример три");
    REQUIRE(telemetry->saves_ok.load() == 2);
    REQUIRE(telemetry->reads_ok.load() == 2);

    /* The audit trail is the table: two versions and all three examples are still there. */
    sqlite3* raw = testing::open_raw(scratch.path());
    REQUIRE(count_rows(raw, "personality_profile") == 2);
    REQUIRE(count_rows(raw, "personality_example") == 3);
    sqlite3_close(raw);
}

/* The mood tag an example was approved for is stored and read back with it, and a row written before the column
   existed — or by a raw statement naming no mood — reads as the untagged example the migration's default stands for. */
TEST_CASE("storage: a style example keeps the mood it was approved for", "[storage]") {
    ScratchStore scratch{"profile-mood"};
    auto store = storage::create_memory_store(scratch.path(), std::make_shared<testing::RecordingTelemetry>());
    REQUIRE(store);
    auto rows = examples({"грустный раз", "без тега"});
    rows.at(0).mood = "sad";
    const auto saved =
        (*store)->save_personality_profile(testing::trace(), version(1, "Ты — Саманта.", 1765000000), rows).result();
    REQUIRE(saved.has_value());

    /* The optional is flattened on purpose: a failed read answers version 0, so the assertions below fail by value
       rather than the case dying on an unchecked optional. */
    const auto tagged = (*store)
                            ->current_personality(testing::trace())
                            .result()
                            .value_or(std::nullopt)
                            .value_or(core::PersonalityProfile{});
    REQUIRE(tagged.version.version == 1);
    REQUIRE(tagged.examples.size() == 2);
    REQUIRE(tagged.examples.at(0).text == "грустный раз");
    REQUIRE(tagged.examples.at(0).mood == "sad");
    REQUIRE(tagged.examples.at(1).mood.empty());

    /* A version this store did not write, with the column left to its default. */
    sqlite3* raw = testing::open_raw(scratch.path());
    testing::exec_raw(raw, "INSERT INTO personality_profile (version, system_prompt, approved_at) "
                           "VALUES (2, 'Ты — другая.', '2025-12-07T10:00:00Z')");
    testing::exec_raw(raw, "INSERT INTO personality_example (version, text) VALUES (2, 'старый пример')");
    sqlite3_close(raw);

    const auto legacy = (*store)
                            ->current_personality(testing::trace())
                            .result()
                            .value_or(std::nullopt)
                            .value_or(core::PersonalityProfile{});
    REQUIRE(legacy.version.version == 2);
    REQUIRE(legacy.examples.size() == 1);
    REQUIRE(legacy.examples.at(0).text == "старый пример");
    REQUIRE(legacy.examples.at(0).mood.empty());
}

/* A version number is claimed once: a second approval of the same number is refused whole, so neither the prompt nor
   half the examples of the refused write land in the table. */
TEST_CASE("storage: a profile version is written whole or not at all, and never reuses a number", "[storage]") {
    ScratchStore scratch{"profile-refused"};
    auto store = storage::create_memory_store(scratch.path(), std::make_shared<testing::RecordingTelemetry>());
    REQUIRE(store);
    REQUIRE((*store)
                ->save_personality_profile(testing::trace(), version(1, "Ты — Саманта.", 1765000000),
                                           examples({"пример раз", "пример два"}))
                .result()
                .has_value());

    const auto refused =
        (*store)
            ->save_personality_profile(testing::trace(), version(1, "подмена", 1765100000), examples({"другой"}))
            .result();
    REQUIRE_FALSE(refused);
    CHECK(refused.error().code == core::ErrorCode::storage_query_fail);

    auto current = (*store)->current_personality(testing::trace()).result();
    REQUIRE(current);
    REQUIRE(current->has_value());
    // NOLINTNEXTLINE(bugprone-unchecked-optional-access) — both REQUIREs above are the check; Catch2's macro is opaque
    const auto& loaded = current->value();
    REQUIRE(loaded.version.system_prompt == "Ты — Саманта.");
    REQUIRE(loaded.examples.size() == 2);

    sqlite3* raw = testing::open_raw(scratch.path());
    REQUIRE(count_rows(raw, "personality_profile") == 1);
    REQUIRE(count_rows(raw, "personality_example") == 2);
    sqlite3_close(raw);
}

/* A date this store did not write is a schema error, never a version the reply path would use silently. */
TEST_CASE("storage: a profile row this store did not write is a schema error", "[storage]") {
    ScratchStore scratch{"profile-bad-row"};
    auto store = storage::create_memory_store(scratch.path(), std::make_shared<testing::RecordingTelemetry>());
    REQUIRE(store);
    sqlite3* raw = testing::open_raw(scratch.path());
    testing::exec_raw(raw, "INSERT INTO personality_profile (version, system_prompt, approved_at) "
                           "VALUES (1, 'подмена', 'yesterday')");
    sqlite3_close(raw);

    auto current = (*store)->current_personality(testing::trace()).result();
    REQUIRE_FALSE(current);
    CHECK(current.error().code == core::ErrorCode::memory_schema_error);
}
