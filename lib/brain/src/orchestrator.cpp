#include "brain/orchestrator.hpp"

#include "core/channel/events.hpp"
#include "telemetry/logger.hpp"

#include <aw/tpl/operation_canceled_exception.hpp>
#include <aw/tpl/threading/tasks/async_sleep.hpp>
#include <aw/tpl/threading/tasks/spawn.hpp>
#include <aw/tpl/threading/tasks/task.hpp>
#include <aw/tobus/event_bus.hpp>

#include <chrono>
#include <fmt/core.h>
#include <random>

namespace tel = aw::smlq_sfw::telemetry;

namespace aw::smlq_sfw::brain {

Orchestrator::Orchestrator(std::shared_ptr<aw::tobus::IEventBus> bus, std::shared_ptr<core::ITelemetry> telemetry)
    : bus_(std::move(bus)),
      telemetry_(std::move(telemetry)) {}

Orchestrator::~Orchestrator() {
    stop();
}

void Orchestrator::start() {
    tel::Info("brain: starting orchestrator");

    /* Handler must return Task<void> — tobus requires the coroutine signature.
       `this` capture is safe: Orchestrator owns the subscription, destroyed on stop(). */
    subscription_ = bus_->subscribe<core::channel::MessageReceivedEvent>(
        // NOLINTNEXTLINE(cppcoreguidelines-avoid-capturing-lambda-coroutines)
        [this](core::channel::MessageReceivedEvent evt) -> aw::tpl::threading::tasks::Task<void> {
            tel::Debug("brain: MessageReceivedEvent trace={} chat={} text_len={}", evt.trace_id, evt.message.chat_id,
                       evt.message.text.size());

            aw::tpl::threading::tasks::co_spawn(tasks_, echo_task(std::move(evt), cancel_.token()),
                                                [](std::exception_ptr ep) {
                                                    if (!ep) return;
                                                    try {
                                                        std::rethrow_exception(ep);
                                                    } catch (const std::exception& e) {
                                                        tel::Error("brain: echo_task failed: {}", e.what());
                                                    }
                                                });
            co_return;
        });

    tel::Info("brain: orchestrator started");
}

void Orchestrator::stop() {
    tel::Info("brain: stopping orchestrator");
    subscription_.reset();
    /* Handlers already past the snapshot may still spawn: drain them before cancelling,
       otherwise a task could join the group after wait() returned. */
    bus_->drain().wait();
    cancel_.cancel();
    tasks_.wait();
    /* Commands published just before cancellation must finish delivery while their consumers still exist. */
    bus_->drain().wait();
    tel::Info("brain: orchestrator stopped");
}

aw::tpl::threading::tasks::Task<void> Orchestrator::echo_task(core::channel::MessageReceivedEvent evt,
                                                              aw::tpl::threading::CancellationToken token) {
    const auto trace = evt.trace_id;
    const auto chat_id = evt.message.chat_id;
    const auto message_id = evt.message.message_id;

    const auto started = std::chrono::steady_clock::now();
    if (token.is_cancellation_requested()) co_return;
    tel::Trace("brain: echo_task start trace={} chat={}", trace, chat_id);

    /* Typing indicator before delay */
    core::channel::SendTypingCommand typing;
    typing.trace_id = trace;
    typing.chat_id = chat_id;
    bus_->publish(typing);
    tel::Debug("brain: published SendTypingCommand trace={}", trace);

    /* Random natural-feeling delay 1.5–3.0s without blocking the receive loop */
    static std::mt19937 gen{std::random_device{}()}; // NOLINT(cert-msc32-c,cert-msc51-cpp)
    static std::uniform_int_distribution<int> dist{1500, 3000};
    const auto delay_ms = dist(gen);

    tel::Trace("brain: delay {}ms trace={}", delay_ms, trace);
    try {
        co_await aw::tpl::threading::tasks::async_sleep(std::chrono::milliseconds(delay_ms), token);
    } catch (const aw::tpl::OperationCanceledException&) {
        tel::Debug("brain: echo_task cancelled trace={}", trace);
        co_return;
    }
    /* The timer may have fired just as stop() cancelled; never publish once shutdown began. */
    if (token.is_cancellation_requested()) co_return;

    /* Echo reply */
    core::channel::SendMessageCommand cmd;
    cmd.trace_id = trace;
    cmd.message.chat_id = chat_id;
    cmd.message.text = fmt::format("Echo: {}", evt.message.text);
    cmd.message.reply_to_message_id = message_id;

    bus_->publish(cmd);
    telemetry_->observe_processing(std::chrono::steady_clock::now() - started);
    tel::Info("brain: echo sent trace={} chat={} reply_len={}", trace, chat_id, cmd.message.text.size());

    co_return;
}

} // namespace aw::smlq_sfw::brain
