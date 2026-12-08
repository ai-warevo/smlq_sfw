/** @file bus.hpp RefusingBus — test support, never public */

/* Hand-written guard: llvm-header-guard only derives guards from include/ paths, which a test header does not have. */
#ifndef CHANNEL_TG_TESTS_FAKES_BUS_HPP
#define CHANNEL_TG_TESTS_FAKES_BUS_HPP

#include <aw/tobus/event_bus.hpp>
#include <aw/tobus/subscription.hpp>
#include <aw/tpl/threading/tasks/task.hpp>

#include <algorithm>
#include <chrono>
#include <condition_variable>
#include <cstdint>
#include <memory>
#include <mutex>
#include <stdexcept>
#include <string_view>
#include <utility>
#include <vector>

namespace aw::smlq_sfw::channel_tg::testing {

/* A bus with a switch, for the two exception boundaries the channel owns: publishing the type it refuses throws the
   way InProcessBus does for two event types that share an id (std::logic_error), or an exception that is not a
   std::exception; subscribing throws while it refuses. Every other event is handed to its subscribers synchronously
   on the publisher's thread, which is enough for handlers that only record, and leaves drain() nothing to wait for. */
class RefusingBus final : public aw::tobus::IEventBus {
public:
    enum class Refusal : std::uint8_t { none, logic_error, unknown };

    /* From now on, publishing E throws as `kind` says; allow() ends it. */
    template <typename E>
    void refuse(Refusal kind) {
        std::scoped_lock lock(state_->m);
        state_->refused_id = aw::tobus::event_type_info<E>().id;
        state_->refusal = kind;
    }
    void allow() {
        std::scoped_lock lock(state_->m);
        state_->refusal = Refusal::none;
    }
    /* From now on every subscribe throws, as a transport that cannot register a handler does. */
    void refuse_subscribes() {
        std::scoped_lock lock(state_->m);
        state_->refuse_subscribes = true;
    }

    /* Holds the publisher inside its publish of E until release_publish(): the subscribers have not run yet, so a
       test can inspect the state a component reached before it published. */
    template <typename E>
    void hold_publish() {
        std::scoped_lock lock(state_->m);
        state_->held_id = aw::tobus::event_type_info<E>().id;
    }
    void release_publish() {
        {
            std::scoped_lock lock(state_->m);
            state_->publish_open = true;
        }
        state_->cv.notify_all();
    }
    /* True once a held publish is inside the bus, waiting for release_publish(). */
    [[nodiscard]] bool wait_publish_held(std::chrono::milliseconds timeout) {
        std::unique_lock lock(state_->m);
        return state_->cv.wait_for(lock, timeout, [this]() { return state_->publish_held; });
    }

    [[nodiscard]] aw::tpl::threading::tasks::Task<void> drain() override { co_return; }
    [[nodiscard]] std::string_view transport_name() const noexcept override { return "test_refusing"; }

protected:
    void publish_raw(const aw::tobus::EventTypeInfo& type, std::shared_ptr<const void> event) override {
        std::vector<aw::tobus::RawEventHandler> handlers;
        Refusal refusal = Refusal::none;
        {
            std::unique_lock lock(state_->m);
            if (state_->held_id == type.id) {
                state_->publish_held = true;
                state_->cv.notify_all();
                state_->cv.wait(lock, [this]() { return state_->publish_open; });
            }
            if (state_->refused_id == type.id) refusal = state_->refusal;
            for (const auto& h : state_->handlers) {
                if (*h.alive && h.id == type.id) handlers.push_back(h.handler);
            }
        }
        if (refusal == Refusal::logic_error) throw std::logic_error("RefusingBus: publish refused by the test");
        /* Not derived from std::exception on purpose: this is the boundary's catch-all branch under test. */
        // NOLINTNEXTLINE(hicpp-exception-baseclass)
        if (refusal == Refusal::unknown) throw NotStd{};
        for (auto& handler : handlers)
            handler(event.get()).wait();
    }

    aw::tobus::Subscription subscribe_raw(const aw::tobus::EventTypeInfo& type,
                                          aw::tobus::RawEventHandler handler) override {
        auto alive = std::make_shared<bool>(true);
        std::scoped_lock lock(state_->m);
        if (state_->refuse_subscribes) throw std::runtime_error("RefusingBus: subscription refused by the test");
        state_->handlers.push_back(Handler{type.id, std::move(handler), alive});
        /* The state is captured, not this: a handle may outlive the bus, and cancelling it is then a no-op. */
        return aw::tobus::Subscription([state = state_, alive] {
            if (!*alive) return;
            *alive = false;
            std::scoped_lock inner_lock(state->m);
            std::erase_if(state->handlers, [&](const Handler& h) { return h.alive == alive; });
        });
    }

private:
    /* Not a std::exception: the boundary's catch-all branch. */
    struct NotStd {};

    struct Handler {
        aw::tobus::EventTypeId id;
        aw::tobus::RawEventHandler handler;
        std::shared_ptr<bool> alive;
    };
    /* Shared with the subscription handles, which may outlive the bus. */
    struct State {
        std::mutex m;
        std::condition_variable cv;
        std::vector<Handler> handlers;
        /* What publish throws for one event type; written by the test, read on the receive thread, both under m. */
        Refusal refusal = Refusal::none;
        aw::tobus::EventTypeId refused_id;
        bool refuse_subscribes = false;
        /* The publish a test holds: that event type, and whether the hold has begun and been released. */
        aw::tobus::EventTypeId held_id;
        bool publish_held = false;
        bool publish_open = false;
    };

    std::shared_ptr<State> state_ = std::make_shared<State>();
};

} // namespace aw::smlq_sfw::channel_tg::testing

#endif // CHANNEL_TG_TESTS_FAKES_BUS_HPP
