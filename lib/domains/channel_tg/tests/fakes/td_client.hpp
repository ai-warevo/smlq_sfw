/** @file td_client.hpp FakeTdClient — test support, never public */

/* Hand-written guard: llvm-header-guard only derives guards from include/ paths, which a test header does not have. */
#ifndef CHANNEL_TG_TESTS_FAKES_TD_CLIENT_HPP
#define CHANNEL_TG_TESTS_FAKES_TD_CLIENT_HPP

#include "channel/tg_channel_factory.hpp"

#include <fmt/core.h>
#include <td/telegram/td_api.h>
#include <td/telegram/td_api.hpp>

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
#include <stdexcept>
#include <string>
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

} // namespace aw::smlq_sfw::channel_tg::testing

#endif // CHANNEL_TG_TESTS_FAKES_TD_CLIENT_HPP
