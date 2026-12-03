#include "telemetry/logger.hpp"

#include <spdlog/sinks/basic_file_sink.h>
#include <spdlog/sinks/stdout_color_sinks.h>
#include <spdlog/spdlog.h>

#include <vector>

#ifdef _WIN32
#include <windows.h>
#endif

namespace aw::smlq_sfw::telemetry {

namespace {
spdlog::level::level_enum ToSpdlog(LogLevel level) noexcept {
    switch (level) {
    case LogLevel::Trace:
        return spdlog::level::trace;
    case LogLevel::Debug:
        return spdlog::level::debug;
    case LogLevel::Info:
        return spdlog::level::info;
    case LogLevel::Warn:
        return spdlog::level::warn;
    case LogLevel::Error:
        return spdlog::level::err;
    case LogLevel::Critical:
        return spdlog::level::critical;
    }
    return spdlog::level::info;
}
} // namespace

void Logger::Init(std::string_view appName) {
#ifdef _WIN32
    SetConsoleOutputCP(CP_UTF8);
    SetConsoleCP(CP_UTF8);
#endif

    auto consoleSink = std::make_shared<spdlog::sinks::stdout_color_sink_mt>();
    auto fileSink = std::make_shared<spdlog::sinks::basic_file_sink_mt>("smlq_sfw.log", true);

    consoleSink->set_pattern("[%H:%M:%S.%e] [%^%l%$] [%s:%#] %v");
    fileSink->set_pattern("[%Y-%m-%d %H:%M:%S.%e] [%l] [%s:%#] %v");

    std::vector<spdlog::sink_ptr> sinks{consoleSink, fileSink};
    auto logger = std::make_shared<spdlog::logger>(std::string(appName), sinks.begin(), sinks.end());

    logger->set_level(spdlog::level::trace);
    logger->flush_on(spdlog::level::err);

    spdlog::set_default_logger(logger);
}

void Logger::Shutdown() {
    spdlog::shutdown();
}

void Logger::SetLevel(LogLevel level) {
    spdlog::set_level(ToSpdlog(level));
}

bool Logger::ShouldLog(LogLevel level) noexcept {
    return spdlog::should_log(ToSpdlog(level));
}

void Logger::LogImpl(LogLevel level, std::source_location loc, std::string_view msg) {
    spdlog::source_loc spdLoc{loc.file_name(), static_cast<int>(loc.line()), loc.function_name()};
    spdlog::default_logger_raw()->log(spdLoc, ToSpdlog(level), msg);
}

} // namespace aw::smlq_sfw::telemetry
