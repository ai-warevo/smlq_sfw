/** @file posix_test.cpp Only where the POSIX half is compiled: the session directory is owner-only */

#include "channel_tg/tg_channel.hpp"
#include "testing.hpp"

#include <aw/tobus/transports/in_process_bus.hpp>
#include <catch2/catch_test_macros.hpp>

#include <filesystem>
#include <memory>
#include <system_error>

/* POSIX-only behaviour: the session directory's mode. The Win32 half restricts the same directory through a DACL,
 * whose assertion lives in platform's win32_test.cpp, so the mode lives here, in the file CMake builds only on
 * POSIX. */

namespace fs = std::filesystem;
namespace testing = aw::smlq_sfw::channel_tg::testing;

namespace {

fs::perms mode_of(const fs::path& dir) {
    return fs::status(dir).permissions() & fs::perms::mask;
}

/* A never-started channel on `db_path`, which the caller may have laid out first. */
std::unique_ptr<aw::smlq_sfw::core::channel::IChannel> channel_on(const fs::path& db_path) {
    aw::smlq_sfw::core::TelegramConfig cfg;
    cfg.tdlib_db_path = db_path.string();
    /* The read side is dropped with the parts: a never-started channel's queries are exercised by test_queries.cpp. */
    return testing::make_test_channel(std::make_shared<aw::tobus::InProcessBus>(), cfg,
                                      std::make_shared<aw::smlq_sfw::core::ITelemetry>())
        .channel;
}

constexpr auto kDbPath = "smlq_channel_tg_dir_mode_test";

} // namespace

TEST_CASE("channel_tg: start() creates the session directory as 0700", "[channel_tg][lifecycle]") {
    const auto db_path = fs::temp_directory_path() / kDbPath;
    fs::remove_all(db_path);
    auto channel = channel_on(db_path);

    channel->start().wait();

    /* The directory holds the account's authorisation key: the owner's alone from its first moment, whatever
     * the umask would have given. */
    REQUIRE(mode_of(db_path) == fs::perms::owner_all);
    channel->stop().wait();
    fs::remove_all(db_path);
}

TEST_CASE("channel_tg: start() restricts a session directory that was open to others, and says so",
          "[channel_tg][lifecycle]") {
    testing::LogCapture log; /* before the channel: it is stopped before the sink goes away */
    const auto db_path = fs::temp_directory_path() / kDbPath;
    fs::remove_all(db_path);
    REQUIRE(fs::create_directory(db_path));
    std::error_code ec;
    fs::permissions(db_path, fs::perms::owner_all | fs::perms::group_all | fs::perms::others_all,
                    fs::perm_options::replace, ec);
    REQUIRE(ec == std::error_code{});
    auto channel = channel_on(db_path);

    channel->start().wait();

    REQUIRE(mode_of(db_path) == fs::perms::owner_all);
    /* A Warn, as the criterion asks, naming the directory that was opened up. */
    const auto line = log.line_containing(spdlog::level::warn, "restricted to its owner");
    INFO(line);
    REQUIRE(line.contains(db_path.string()));
    channel->stop().wait();
    fs::remove_all(db_path);
}
