#ifndef TELEMETRY_LOGGER_HPP
#define TELEMETRY_LOGGER_HPP

#include "core/types.hpp"

#include <cstddef>
#include <filesystem>
#include <format>
#include <source_location>
#include <string_view>

namespace aw::smlq_sfw::telemetry {

/* One ladder for config and the logger: the enum is core's, validated there from config.json. */
using LogLevel = core::LogLevel;

class Logger {
public:
    /* The console sink and the flush policy of every sink: Warn and above are written through before the call
       returns, the rest once a second. Called before config.json is loaded — a config error needs a console to be
       reported on — so the file sink is attached afterwards, from the config, by OpenFile(). */
    static void Init(std::string_view appName = "smlq_sfw");
    /* Attaches the file sink: `file` is appended to (a missing parent directory is created) and, whenever it
       reaches `max_size_mb`, renamed to `<name>.1<ext>`, then `.2<ext>`, …, keeping `max_files` rotated files. An
       empty path leaves the logger console-only; so does a file that cannot be opened (read-only rootfs, unwritable
       directory) — a Warn, never a failed start. The level in effect is kept. */
    static void OpenFile(const std::filesystem::path& file, std::size_t max_size_mb, std::size_t max_files);
    /* Flushes every sink, then tears the registry down. Safe to call again; late callers are dropped. */
    static void Shutdown();
    static void SetLevel(LogLevel level);
    static bool ShouldLog(LogLevel level) noexcept;
    static void LogImpl(LogLevel level, std::source_location loc, std::string_view msg);
};

template <LogLevel Level, typename... Args>
struct Log {
    explicit Log(std::format_string<Args...> fmt, Args&&... args,
                 std::source_location loc = std::source_location::current()) {
        if (Logger::ShouldLog(Level)) {
            Logger::LogImpl(Level, loc, std::format(fmt, std::forward<Args>(args)...));
        }
    }
};

template <typename... Args>
struct Trace : Log<LogLevel::Trace, Args...> {
    using Log<LogLevel::Trace, Args...>::Log;
};
template <typename... Args>
struct Debug : Log<LogLevel::Debug, Args...> {
    using Log<LogLevel::Debug, Args...>::Log;
};
template <typename... Args>
struct Info : Log<LogLevel::Info, Args...> {
    using Log<LogLevel::Info, Args...>::Log;
};
template <typename... Args>
struct Warn : Log<LogLevel::Warn, Args...> {
    using Log<LogLevel::Warn, Args...>::Log;
};
template <typename... Args>
struct Error : Log<LogLevel::Error, Args...> {
    using Log<LogLevel::Error, Args...>::Log;
};
template <typename... Args>
struct Critical : Log<LogLevel::Critical, Args...> {
    using Log<LogLevel::Critical, Args...>::Log;
};

template <typename... Args>
Trace(std::format_string<Args...>, Args&&...) -> Trace<Args...>;
template <typename... Args>
Debug(std::format_string<Args...>, Args&&...) -> Debug<Args...>;
template <typename... Args>
Info(std::format_string<Args...>, Args&&...) -> Info<Args...>;
template <typename... Args>
Warn(std::format_string<Args...>, Args&&...) -> Warn<Args...>;
template <typename... Args>
Error(std::format_string<Args...>, Args&&...) -> Error<Args...>;
template <typename... Args>
Critical(std::format_string<Args...>, Args&&...) -> Critical<Args...>;

} // namespace aw::smlq_sfw::telemetry

#endif // TELEMETRY_LOGGER_HPP
