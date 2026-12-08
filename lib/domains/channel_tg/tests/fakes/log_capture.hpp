/** @file log_capture.hpp LogCapture — test support, never public */

/* Hand-written guard: llvm-header-guard only derives guards from include/ paths, which a test header does not have. */
#ifndef CHANNEL_TG_TESTS_FAKES_LOG_CAPTURE_HPP
#define CHANNEL_TG_TESTS_FAKES_LOG_CAPTURE_HPP

#include <fmt/core.h>
#include <spdlog/sinks/base_sink.h>
#include <spdlog/spdlog.h>

#include <chrono>
#include <memory>
#include <mutex>
#include <string>
#include <string_view>
#include <thread>
#include <vector>

namespace aw::smlq_sfw::channel_tg::testing {

/* Captures what the channel logs for one test: telemetry::Logger writes to spdlog's default logger, so a logger
   with this sink installed as the default sees every line. Declare it before the Fixture, so the channel is stopped
   before the sink goes away. */
class LogCapture final {
public:
    LogCapture()
        : sink_(std::make_shared<Sink>()),
          previous_(spdlog::default_logger()) {
        auto logger = std::make_shared<spdlog::logger>("capture", sink_);
        logger->set_level(spdlog::level::trace);
        spdlog::set_default_logger(std::move(logger));
    }
    ~LogCapture() { spdlog::set_default_logger(previous_); }

    /* Every line logged since construction, as "[level] message". */
    [[nodiscard]] std::vector<std::string> lines() const { return sink_->lines(); }

    /* The first line containing `what`, or empty: assert on it with `.contains(...)` so a missing line fails visibly. */
    [[nodiscard]] std::string line_containing(std::string_view what) const {
        for (const auto& line : lines())
            if (line.contains(what)) return line;
        return {};
    }

    /* The same, but only a line logged at `level`: a Warn is asserted as a Warn, not merely as some line. */
    [[nodiscard]] std::string line_containing(spdlog::level::level_enum level, std::string_view what) const {
        const auto line = line_containing(what);
        return line.starts_with(fmt::format("[{}] ", spdlog::level::to_string_view(level))) ? line : std::string{};
    }

    /* Polls until a line at `level` containing `what` was logged. The receive loop's steps have no handle a test
       could wait on, so the line each step logs is what tells the test the step has begun. */
    [[nodiscard]] bool wait_for_line(spdlog::level::level_enum level, std::string_view what,
                                     std::chrono::milliseconds timeout = std::chrono::seconds{2}) const {
        const auto until = std::chrono::steady_clock::now() + timeout;
        while (std::chrono::steady_clock::now() < until) {
            if (!line_containing(level, what).empty()) return true;
            std::this_thread::sleep_for(std::chrono::milliseconds{1});
        }
        return false;
    }

private:
    class Sink final : public spdlog::sinks::base_sink<std::mutex> {
    public:
        [[nodiscard]] std::vector<std::string> lines() {
            std::scoped_lock lock(mutex_);
            return lines_;
        }

    protected:
        /* Runs under base_sink's mutex_, the one lines() takes. */
        void sink_it_(const spdlog::details::log_msg& msg) override {
            lines_.push_back(fmt::format("[{}] {}", spdlog::level::to_string_view(msg.level), msg.payload));
        }
        void flush_() override {}

    private:
        std::vector<std::string> lines_;
    };

    std::shared_ptr<Sink> sink_;
    std::shared_ptr<spdlog::logger> previous_;
};

} // namespace aw::smlq_sfw::channel_tg::testing

#endif // CHANNEL_TG_TESTS_FAKES_LOG_CAPTURE_HPP
