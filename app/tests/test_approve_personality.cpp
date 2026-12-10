/** @file test_approve_personality.cpp --approve-personality from end to end: validate, redact, append the next version
    and log one record; a refused profile writes nothing */

#include "app/personality.hpp"

#include "storage/memory_store_factory.hpp"
#include "telemetry/logger.hpp"
#include "test_env.hpp"

#include "core/trace_id.hpp"

#include <catch2/catch_test_macros.hpp>
#include <fmt/core.h>
#include <nlohmann/json.hpp>

#include <chrono>
#include <cstddef>
#include <filesystem>
#include <fstream>
#include <iterator>
#include <memory>
#include <optional>
#include <string>
#include <string_view>
#include <vector>

namespace fs = std::filesystem;
namespace app = aw::smlq_sfw::app;
namespace core = aw::smlq_sfw::core;
namespace storage = aw::smlq_sfw::infra::storage;

namespace {

constexpr std::string_view kPhone = "+7 (916) 123-45-67";
constexpr std::string_view kEmail = "sam@example.com";

/* The case's own directory under TMPDIR: the profile files, the database inside it and the run's log. */
class ScratchProfile {
public:
    explicit ScratchProfile(std::string_view name)
        : root_(fs::temp_directory_path() / "smlq_approve_tests" / std::string{name}) {
        std::error_code error;
        fs::remove_all(root_, error);
        fs::create_directories(root_, error);
        REQUIRE(!error);
    }
    ~ScratchProfile() {
        std::error_code error;
        fs::remove_all(root_, error);
    }
    ScratchProfile(const ScratchProfile&) = delete;
    ScratchProfile& operator=(const ScratchProfile&) = delete;

    [[nodiscard]] std::string file(std::string_view contents, std::string_view name = "profile.json") const {
        const auto path = (root_ / name).string();
        std::ofstream out{path, std::ios::binary};
        out << contents;
        out.close();
        return path;
    }
    [[nodiscard]] std::string database() const { return (root_ / "state.sqlite3").string(); }
    [[nodiscard]] std::string log() const { return (root_ / "run.log").string(); }

private:
    fs::path root_;
};

/* One run of the command, with the log it wrote: the record is what an operator reads, so it is read back here. */
struct CommandRun {
    int code = -1;
    std::string log;
};

core::Config config_at(const std::string& database) {
    core::Config config;
    config.storage.path = database;
    return config;
}

/* The command against a real database at `path`, with the logger writing one file the case reads afterwards. */
CommandRun run(const core::Config& config, const std::string& log_path, const std::string& path) {
    /* The logger appends: a case that runs the command twice reads only the second run's record by truncating the
       file each time. */
    std::error_code ignored;
    fs::remove(log_path, ignored);
    aw::smlq_sfw::telemetry::Logger::Init("approve-test");
    aw::smlq_sfw::telemetry::Logger::OpenFile(log_path, 16, 3);
    CommandRun result;
    result.code = app::approve_personality(config, path);
    aw::smlq_sfw::telemetry::Logger::Shutdown();
    std::ifstream in{log_path};
    result.log.assign(std::istreambuf_iterator<char>{in}, std::istreambuf_iterator<char>{});
    return result;
}

/* The profile the running bot would read, as the command left it. */
std::optional<core::PersonalityProfile> stored(const std::string& database) {
    auto store = storage::create_memory_store(database, std::make_shared<core::ITelemetry>());
    REQUIRE(store);
    core::RandomTraceIdSource trace_id;
    auto current = (*store)->current_personality(trace_id()).result();
    REQUIRE(current);
    return *current;
}

std::string profile_json(std::string prompt, std::vector<std::string> examples) {
    nlohmann::json document = nlohmann::json::object();
    document.emplace("system_prompt", std::move(prompt));
    document.emplace("examples", std::move(examples));
    return document.dump();
}

} // namespace

/* The approval redacts before the insert — a phone number in an approved persona would otherwise live in the
   database and reach every later prompt — and logs one record naming the version, the example count and the removed
   count, never the text. */
TEST_CASE("app: --approve-personality redacts before the insert and logs one record", "[app][personality]") {
    ScratchProfile scratch{"approve"};
    const auto config = config_at(scratch.database());
    const auto path = scratch.file(profile_json(fmt::format("Ты — Саманта. Мой номер {}.", kPhone),
                                                {fmt::format("Пиши на {}.", kEmail), "ага, ясно"}));
    /* The store keeps whole seconds (docs/MEMORY.md § Schema), so the comparison is on that granularity. */
    const auto before = std::chrono::floor<std::chrono::seconds>(std::chrono::system_clock::now());

    const auto run_result = run(config, scratch.log(), path);

    REQUIRE(run_result.code == 0);
    REQUIRE(run_result.log.contains("app: personality approved version=1 examples=2 redacted=2"));
    /* The bytes that were redacted never appear in the record. */
    REQUIRE_FALSE(run_result.log.contains("916"));
    REQUIRE_FALSE(run_result.log.contains(kEmail));

    const auto profile = stored(scratch.database());
    REQUIRE(profile.has_value());
    // NOLINTNEXTLINE(bugprone-unchecked-optional-access) — the REQUIRE above is the check; Catch2's macro is opaque
    const auto& loaded = profile.value();
    REQUIRE(loaded.version.version == 1);
    REQUIRE(loaded.version.approved_at >= before);
    REQUIRE(loaded.examples.size() == 2);
    REQUIRE(loaded.version.system_prompt.contains("[redacted]"));
    REQUIRE_FALSE(loaded.version.system_prompt.contains("916"));
    REQUIRE_FALSE(loaded.examples.at(0).text.contains(kEmail));
    REQUIRE(loaded.examples.at(1).text == "ага, ясно");
}

/* A profile is append-only: the second approval is version 2 and the running bot reads it, not the first one. */
TEST_CASE("app: a second approval appends version 2 and the bot reads it", "[app][personality]") {
    ScratchProfile scratch{"approve-twice"};
    const auto config = config_at(scratch.database());

    const auto first = run(config, scratch.log(), scratch.file(profile_json("Ты — Саманта.", {"пример раз"})));
    REQUIRE(first.code == 0);
    const auto second =
        run(config, scratch.log(), scratch.file(profile_json("Ты — Саманта, версия два.", {"пример два"})));
    REQUIRE(second.code == 0);
    REQUIRE(second.log.contains("app: personality approved version=2 examples=1"));

    const auto profile = stored(scratch.database());
    REQUIRE(profile.has_value());
    // NOLINTNEXTLINE(bugprone-unchecked-optional-access) — the REQUIRE above is the check; Catch2's macro is opaque
    const auto& loaded = profile.value();
    REQUIRE(loaded.version.version == 2);
    REQUIRE(loaded.version.system_prompt == "Ты — Саманта, версия два.");
    REQUIRE(loaded.examples.size() == 1);
    REQUIRE(loaded.examples.at(0).text == "пример два");
}

/* Every refusal happens before a row is written, and the record names the setting, never the text. */
TEST_CASE("app: a profile the operator got wrong is refused and writes nothing", "[app][personality]") {
    ScratchProfile scratch{"approve-refused"};
    const auto config = config_at(scratch.database());

    struct Case {
        std::string what;
        std::string contents;
        std::string_view message;
    };
    const std::vector<Case> cases{
        {"empty prompt", profile_json("", {"пример"}), "system_prompt is empty"},
        {"six examples", profile_json("Ты — Саманта.", {"1", "2", "3", "4", "5", "6"}), "at most 5"},
        {"unknown key",
         R"({"system_prompt":"Ты — Саманта.","promt":"x"}), "unknown key 'promt'"},
        {"example past its bound", profile_json("Ты — Саманта.", {std::string(app::kMaxProfileExampleBytes + 1, 'a')}),
         "an example exceeds 2000 bytes"},
        {"not JSON", R"({"system_prompt":")" +
             std::string(kPhone),
         "not valid JSON"},
        {"file past the ceiling", std::string(app::kMaxProfileFileBytes + 1, 'a'), "exceeds 65536 bytes"},
    };
    for (const auto& item : cases) {
        INFO("refused: " << item.what);
        const auto run_result = run(config, scratch.log(), scratch.file(item.contents));
        REQUIRE(run_result.code == 1);
        REQUIRE(run_result.log.contains("app: personality refused"));
        REQUIRE(run_result.log.contains(item.message));
        /* The test's own failure message must not carry the text either: the number and the address are asserted
           against the log, never echoed into a Catch2 message. */
        REQUIRE_FALSE(run_result.log.contains("916"));
        REQUIRE_FALSE(run_result.log.contains(kEmail));
        REQUIRE_FALSE(stored(scratch.database()).has_value());
    }
}
