/** @file testing.hpp FakeTdClient, FakeClock, make_test_channel — test support, never public */

/* Hand-written guard: llvm-header-guard only derives guards from include/ paths, which a test header does not have. */
#ifndef CHANNEL_TG_TESTS_TESTING_HPP
#define CHANNEL_TG_TESTS_TESTING_HPP

/* Test support for channel_tg. Lives in tests/, not include/: it pulls TDLib in through the private client seam,
   which must stay invisible to every domain that links channel_tg. */

#include "channel/tg_channel_factory.hpp"
#include "platform/secret_string.hpp"

#include <fmt/core.h>
#include <spdlog/sinks/base_sink.h>
#include <spdlog/spdlog.h>

#include <algorithm>
#include <atomic>
#include <chrono>
#include <condition_variable>
#include <cstddef>
#include <cstdint>
#include <deque>
#include <memory>
#include <mutex>
#include <optional>
#include <ranges>
#include <stop_token>
#include <stdexcept>
#include <string>
#include <string_view>
#include <thread>
#include <unordered_set>
#include <utility>
#include <vector>

namespace aw::smlq_sfw::channel_tg::testing {

/* Records every function the channel sends and replays scripted updates/responses; receive() blocks like the real
   client, so the receive loop runs unchanged. Thread-safe: the channel sends and receives from its own threads.
   close is answered the way TDLib answers it — authorizationStateClosing, then authorizationStateClosed — unless a
   test turns that off to exercise the close deadline. */
class FakeTdClient final : public ITdClient {
public:
    void send(std::uint64_t request_id, td::td_api::object_ptr<td::td_api::Function> request) override {
        const bool is_close = request->get_id() == td::td_api::close::ID;
        if (const auto id = throw_on_.load(); id != 0 && request->get_id() == id) {
            throw std::runtime_error(fmt::format("FakeTdClient: refusing function_id={}", id));
        }
        if (const auto id = hold_sends_of_.load(); id != 0 && request->get_id() == id) {
            std::unique_lock lock(m_);
            send_held_ = true;
            cv_.notify_all();
            cv_.wait(lock, [this]() { return send_held_open_; });
        }
        {
            std::scoped_lock lock(m_);
            sent_.push_back(Sent{request_id, std::move(request)});
        }
        cv_.notify_all();
        if (is_close && auto_close_) {
            push_update(td::td_api::make_object<td::td_api::updateAuthorizationState>(
                td::td_api::make_object<td::td_api::authorizationStateClosing>()));
            push_update(td::td_api::make_object<td::td_api::updateAuthorizationState>(
                td::td_api::make_object<td::td_api::authorizationStateClosed>()));
        }
    }

    /* Holds every send of this function id inside the fake until release_held_sends(): a delivery stays in flight, so a
       test can tear the channel down around it — the race the client's guarded snapshot exists for. */
    void hold_sends(std::int32_t function_id) { hold_sends_of_ = function_id; }
    void release_held_sends() {
        {
            std::scoped_lock lock(m_);
            send_held_open_ = true;
        }
        cv_.notify_all();
    }
    /* True once a held send is inside the fake: the delivery is past the channel's own checks. */
    [[nodiscard]] bool wait_send_held(std::chrono::milliseconds timeout) {
        std::unique_lock lock(m_);
        return cv_.wait_for(lock, timeout, [this]() { return send_held_; });
    }

    /* Whether a sent close is confirmed; on by default. */
    void set_auto_close(bool enabled) { auto_close_ = enabled; }

    /* Makes every later send of this function id throw, as a client in a broken state does: the channel's own
       boundaries are what must keep that from ending the process. */
    void throw_on(std::int32_t function_id) { throw_on_ = function_id; }

    /* Blocks like the real client, but for at most 10ms: the loop re-enters receive() that often, so stop() in a test
       is quick. While it waits it reports itself idle, so wait_idle() can tell that the loop has consumed everything
       queued before and finished acting on it. */
    [[nodiscard]] TdResponse receive(double timeout) override {
        std::unique_lock lock(m_);
        if (inbox_.empty()) {
            waiting_ = true;
            cv_.notify_all();
            cv_.wait_for(lock, std::chrono::duration<double>(std::min(timeout, 0.01)),
                         [this]() { return !inbox_.empty(); });
            waiting_ = false;
            if (inbox_.empty()) return {};
        }
        auto response = std::move(inbox_.front());
        inbox_.pop_front();
        return response;
    }

    /* Queues an update (request_id 0) or a response for the receive loop to pick up. */
    void push_update(td::td_api::object_ptr<td::td_api::Object> update) { push(TdResponse{0, std::move(update)}); }
    void push_response(std::uint64_t request_id, td::td_api::object_ptr<td::td_api::Object> result) {
        push(TdResponse{request_id, std::move(result)});
    }

    /* Answers the oldest request of type Request that has no answer yet, under that request's id, as TDLib would:
       calling it again answers the next one, which is how a re-prompted request is rejected in turn. */
    template <typename Request>
    void respond(td::td_api::object_ptr<td::td_api::Object> result) {
        std::optional<std::uint64_t> id;
        {
            std::scoped_lock lock(m_);
            for (const auto& s : sent_) {
                if (s.request->get_id() == Request::ID && !answered_.contains(s.request_id)) {
                    id = s.request_id;
                    answered_.insert(*id);
                    break;
                }
            }
        }
        if (id) push(TdResponse{*id, std::move(result)});
    }

    /* Function ids of the sent requests, oldest first. */
    [[nodiscard]] std::vector<std::int32_t> sent_function_ids() const {
        std::scoped_lock lock(m_);
        std::vector<std::int32_t> ids;
        ids.reserve(sent_.size());
        for (const auto& s : sent_)
            ids.push_back(s.request->get_id());
        return ids;
    }

    /* Number of sent requests of type Request whose fields satisfy `pred`, e.g. the sends to one chat. */
    template <typename Request, typename Pred>
    [[nodiscard]] std::size_t count_where(Pred&& pred) const {
        std::scoped_lock lock(m_);
        return static_cast<std::size_t>(std::ranges::count_if(sent_, [&](const Sent& s) {
            if (s.request->get_id() != Request::ID) return false;
            // NOLINTNEXTLINE(cppcoreguidelines-pro-type-static-cast-downcast) — TDLib has no RTTI
            return std::forward<Pred>(pred)(static_cast<const Request&>(*s.request));
        }));
    }

    /* What `map` returns for every sent request of type Request, oldest first — the texts of the parts a long
       message was split into, for instance; with_request sees the first only. */
    template <typename Request, typename Map>
    [[nodiscard]] auto collect(Map map) const {
        std::scoped_lock lock(m_);
        std::vector<decltype(map(std::declval<const Request&>()))> out;
        for (const auto& s : sent_) {
            if (s.request->get_id() != Request::ID) continue;
            // NOLINTNEXTLINE(cppcoreguidelines-pro-type-static-cast-downcast) — TDLib has no RTTI
            out.push_back(map(static_cast<const Request&>(*s.request)));
        }
        return out;
    }

    /* Forgets the recorded requests so a test can assert on exactly what a later step sends. */
    void clear_sent() {
        std::scoped_lock lock(m_);
        sent_.clear();
        answered_.clear();
    }

    /* Runs `inspect` on the first sent request of type Request; returns false when there is none. Runs under the
       fake's lock, so the reference is valid for the duration of the call only. */
    template <typename Request, typename Inspect>
    [[nodiscard]] bool with_request(Inspect&& inspect) const {
        std::scoped_lock lock(m_);
        for (const auto& s : sent_) {
            if (s.request->get_id() != Request::ID) continue;
            // NOLINTNEXTLINE(cppcoreguidelines-pro-type-static-cast-downcast) — TDLib has no RTTI
            return std::forward<Inspect>(inspect)(static_cast<const Request&>(*s.request));
        }
        return false;
    }

    /* Blocks until `count` requests with this function id were sent, or the timeout passes. */
    [[nodiscard]] bool wait_for_function(std::int32_t function_id, std::chrono::milliseconds timeout,
                                         std::size_t count = 1) {
        std::unique_lock lock(m_);
        return cv_.wait_for(lock, timeout, [&]() {
            const auto sent = std::ranges::count(sent_, function_id, [](const Sent& s) { return s.request->get_id(); });
            return std::cmp_greater_equal(sent, count);
        });
    }

    /* True once the receive loop is back in receive() with nothing queued: everything pushed before has been fully
       processed, telemetry calls and bus publishes included. False when the loop is not running. */
    [[nodiscard]] bool wait_idle(std::chrono::milliseconds timeout) {
        std::unique_lock lock(m_);
        return cv_.wait_for(lock, timeout, [this]() { return waiting_ && inbox_.empty(); });
    }

private:
    struct Sent {
        std::uint64_t request_id;
        td::td_api::object_ptr<td::td_api::Function> request;
    };

    void push(TdResponse response) {
        std::scoped_lock lock(m_);
        inbox_.push_back(std::move(response));
        cv_.notify_all();
    }

    mutable std::mutex m_;
    std::condition_variable cv_;
    std::deque<TdResponse> inbox_;
    std::vector<Sent> sent_;
    std::unordered_set<std::uint64_t> answered_;
    bool waiting_ = false;
    std::atomic<bool> auto_close_{true};
    /* 0: no send throws. Written by the test, read on the thread that sends. */
    std::atomic<std::int32_t> throw_on_{0};
    /* 0: no send is held; otherwise that function id waits for send_held_open_. Same writer/reader split. */
    std::atomic<std::int32_t> hold_sends_of_{0};
    bool send_held_ = false;
    bool send_held_open_ = false;
};

/* Deterministic steady clock for the token buckets: tests advance it instead of sleeping. The receive loop reads it
   on its own thread while the test advances it, so the time is atomic. */
struct FakeClock {
    std::atomic<std::chrono::steady_clock::time_point> t{std::chrono::steady_clock::now()};
    [[nodiscard]] std::chrono::steady_clock::time_point operator()() const { return t.load(); }
    void advance(std::chrono::milliseconds d) { t.store(t.load() + d); }
};

/* The sequential source is documented as single-threaded, and a terminal event is now stamped on whichever thread
   reported it — the receive loop, or the prompt thread on a missing credential. One lock keeps the ids the tests pin
   deterministic and the shared counter race-free for TSan. */
class LockedTraceIdSource {
public:
    [[nodiscard]] core::TraceId operator()() {
        std::scoped_lock lock(m_);
        return source_();
    }

private:
    std::mutex m_;
    core::SequentialTraceIdSource source_;
};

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

/* Every default is inert, so no test ever starts a process, reads stdin or builds the real client: a prompt reached
   by accident fails closed instead of hanging. Pass a shared FakeTdClient to observe what the channel sends and a
   FakeClock to drive the rate limits; start() is what makes the channel open its client. The shutdown steps wait for
   nothing unless a test passes a budget — a frozen FakeClock would never let one pass. */
inline std::unique_ptr<aw::smlq_sfw::core::channel::IChannel> make_test_channel(
    std::shared_ptr<aw::tobus::IEventBus> bus, const aw::smlq_sfw::core::TelegramConfig& config,
    std::shared_ptr<aw::smlq_sfw::core::ITelemetry> telemetry,
    qr_renderer_fn qr_renderer = [](const std::string&) -> int { return 0; },
    auth_input_fn auth_input = [](AuthCredential, std::stop_token) -> std::optional<platform::SecretString> {
        return std::nullopt;
    },
    td_client_fn td_client = []() -> std::shared_ptr<ITdClient> { return std::make_shared<FakeTdClient>(); },
    steady_clock_fn clock = {}, trace_id_fn trace_id = core::make_trace_id_fn(std::make_shared<LockedTraceIdSource>()),
    std::chrono::milliseconds shutdown_step_timeout = std::chrono::milliseconds{0}) {
    return make_channel(std::move(bus), config, std::move(telemetry), std::move(qr_renderer), std::move(auth_input),
                        std::move(td_client), std::move(clock), std::move(trace_id), shutdown_step_timeout);
}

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

#endif // CHANNEL_TG_TESTS_TESTING_HPP
