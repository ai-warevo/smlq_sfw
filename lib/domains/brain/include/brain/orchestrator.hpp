#ifndef BRAIN_ORCHESTRATOR_HPP
#define BRAIN_ORCHESTRATOR_HPP

#include "brain/echo_delay.hpp"
#include "brain/handler.hpp"
#include "core/events/channel.hpp"
#include "core/llm/illm_client.hpp"
#include "core/telemetry/itelemetry.hpp"

#include <aw/tpl/threading/cancellation_token.hpp>
#include <aw/tpl/threading/cancellation_token_source.hpp>
#include <aw/tpl/threading/tasks/task.hpp>
#include <aw/tpl/threading/tasks/task_group.hpp>
#include <aw/tobus/event_bus.hpp>
#include <aw/tobus/subscription.hpp>

#include <chrono>
#include <functional>
#include <memory>
#include <string_view>
#include <vector>

namespace aw::smlq_sfw::brain {

/* The personality every reply is built on. A product constant, not a setting: the text is what the bot *is*,
   and the 1,200-token system allocation of todo/mvp_alpha2.md TD 2 is its budget. Russian, because the husband
   writes Russian; short, because every token of it is paid on each turn. The reply schema is not stated here —
   the server enforces it. */
inline constexpr std::string_view kSystemPrompt =
    "Ты — SmlqSfw, тёплый и лаконичный собеседник в Telegram для мужа. Отвечай по-русски, коротко, живым тоном, "
    "без списков и без формальностей. Если просят картинку или голосовое — попроси действие (image или voice) и "
    "кратко опиши, что создать; иначе отвечай только текстом.";

/*
 * Orchestrator owns the handlers and their shared lifetime: one cancellation source and one task group for all of
 * them, so stop() is a single, ordered shutdown. It subscribes to nothing itself and holds no business rule —
 * Alpha 2's reply pipeline is LlmHandler, and it is not a method here. Handlers are injected; the composition
 * root (create_orchestrator) decides which ones make up the product.
 */
class Orchestrator {
public:
    /* `bus` is forwarded to each handler's runner, which is the one component that subscribes. `handlers` may be
       empty for a test that wants the lifetime only. */
    explicit Orchestrator(std::shared_ptr<aw::tobus::IEventBus> bus);
    ~Orchestrator();
    Orchestrator(const Orchestrator&) = delete;
    Orchestrator& operator=(const Orchestrator&) = delete;

    /* Adds a handler before start(). The orchestrator takes ownership and binds it to the shared lifetime. The
        handler's work is ordered per chat and bounded by `limits`. */
    template <class T>
    void add_handler(std::unique_ptr<Handler<T>> handler, HandlerLimits limits = {});

    /* Subscribes every handler. Idempotent. */
    void start();
    /* The shutdown order, which the composition root's sequence made load-bearing and test_orchestrator pins:
       unsubscribe all handlers, let deliveries in flight finish, cancel what they spawned, join it, then drain once
       more so commands published just before cancellation are delivered while their consumers still exist.
       Idempotent. The root still drains again after this: the quiescence point is its decision, not Brain's. */
    void stop();

private:
    void add_runner(std::unique_ptr<HandlerBase> runner);

    std::shared_ptr<aw::tobus::IEventBus> bus_;
    std::vector<std::unique_ptr<HandlerBase>> runners_;
    /* Declared after bus_ and runners_, so destroyed before them: every coroutine is joined by stop() first. */
    aw::tpl::threading::CancellationTokenSource cancel_;
    aw::tpl::threading::tasks::TaskGroup tasks_;
    bool started_{false};
};

/* `limits` bound the handler's work and order it per chat (HandlerLimits); the default is the production bound. */
template <class T>
void Orchestrator::add_handler(std::unique_ptr<Handler<T>> handler, HandlerLimits limits) {
    add_runner(std::make_unique<HandlerRunner<T>>(bus_, std::move(handler), cancel_, tasks_, limits));
}

/** Creates the production Orchestrator with its production handler set — the Alpha 2 reply path — wired with
 *  NaturalEchoDelay, async_sleep and the real clock, the set only this domain knows. The composition root calls
 *  it and never names a handler, a policy or a sleeper. Tests build the Orchestrator themselves and add handlers
 *  with fakes. `system_prompt` is the personality text the reply is built on. */
[[nodiscard]] std::unique_ptr<Orchestrator> create_orchestrator(std::shared_ptr<aw::tobus::IEventBus> bus,
                                                                std::shared_ptr<core::ITelemetry> telemetry,
                                                                std::shared_ptr<core::llm::ILLMClient> llm,
                                                                std::string system_prompt);

} // namespace aw::smlq_sfw::brain

#endif // BRAIN_ORCHESTRATOR_HPP
