/** @file testing.hpp FixedDelay, RecordingSleep, FakeClock, make_echo_orchestrator */

/* Hand-written guard: llvm-header-guard only derives guards from include/ paths, which a test header does not have. */
#ifndef BRAIN_TESTS_TESTING_HPP
#define BRAIN_TESTS_TESTING_HPP

/* Test support for brain. Lives in tests/, not include/: it is the production set of injected collaborators with
   every real-time and random element replaced by a deterministic one. */

#include "brain/orchestrator.hpp"
#include "echo_handler.hpp"

#include <aw/tpl/threading/tasks/async_sleep.hpp>

#include <fmt/core.h>
#include <spdlog/sinks/base_sink.h>
#include <spdlog/spdlog.h>

#include <chrono>
#include <memory>
#include <mutex>
#include <string>
#include <string_view>
#include <vector>

namespace aw::smlq_sfw::brain::testing {

/* Captures what a handler or the runner logs for one test: telemetry::Logger writes to spdlog's default logger, so
   a logger with this sink installed as the default sees every line. Declare it before the Orchestrator, so the
   runner is stopped before the sink goes away. */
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

    /* The first line logged at `level` that contains `what`, or empty: a Warn is asserted as a Warn, not merely as
       some line. */
    [[nodiscard]] std::string line_containing(spdlog::level::level_enum level, std::string_view what) {
        for (const auto& line : sink_->lines()) {
            if (line.contains(what) && line.starts_with(fmt::format("[{}] ", spdlog::level::to_string_view(level))))
                return line;
        }
        return {};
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

/* Every pick returns the same delay; zero makes the sleeper below never suspend. */
struct FixedDelay final : EchoDelayPolicy {
    std::chrono::milliseconds value;
    explicit FixedDelay(std::chrono::milliseconds v)
        : value(v) {}
    [[nodiscard]] std::chrono::milliseconds pick() override { return value; }
};

/* Records the durations the handler asked for and returns an already-ready awaiter: await_ready() is true for a
   zero duration, so the coroutine never suspends and a test never waits. Echo tasks run on pool threads at the same
   time, so the record is guarded; the lock is shared because sleep_fn requires a copyable callable. */
struct RecordingSleep {
    std::shared_ptr<std::vector<std::chrono::milliseconds>> asked =
        std::make_shared<std::vector<std::chrono::milliseconds>>();
    std::shared_ptr<std::mutex> mu = std::make_shared<std::mutex>();

    [[nodiscard]] aw::tpl::threading::tasks::detail::CancelableSleepAwaiter
    operator()(std::chrono::milliseconds d, aw::tpl::threading::CancellationToken token) const {
        std::scoped_lock lock(*mu);
        asked->push_back(d);
        return {std::chrono::milliseconds{0}, token};
    }
};

/* A steady clock the test advances by hand; the processing-time observation is whatever it says it is. */
struct FakeClock {
    std::chrono::steady_clock::time_point t = std::chrono::steady_clock::now();
    [[nodiscard]] std::chrono::steady_clock::time_point operator()() const { return t; }
    void advance(std::chrono::milliseconds d) { t += d; }
};

/* The production shape with every seam in the test's hands: an Orchestrator whose one handler is the real
   EchoHandler, built with the rig's delay policy, sleeper and clock. What the old Orchestrator constructor hid in
   one call is now two injected pieces, which is the point of the split. */
inline std::unique_ptr<Orchestrator> make_echo_orchestrator(std::shared_ptr<aw::tobus::IEventBus> bus,
                                                            std::shared_ptr<core::ITelemetry> telemetry,
                                                            std::shared_ptr<EchoDelayPolicy> delay, sleep_fn sleep,
                                                            steady_clock_fn clock, HandlerLimits limits = {}) {
    auto orchestrator = std::make_unique<Orchestrator>(bus);
    orchestrator->add_handler<core::channel::MessageReceivedEvent>(
        std::make_unique<EchoHandler>(std::move(bus), std::move(telemetry), std::move(delay), std::move(sleep),
                                      std::move(clock)),
        limits);
    return orchestrator;
}

} // namespace aw::smlq_sfw::brain::testing

#endif // BRAIN_TESTS_TESTING_HPP
