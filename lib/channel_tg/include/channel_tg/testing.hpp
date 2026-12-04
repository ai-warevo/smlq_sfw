#ifndef CHANNEL_TG_TESTING_HPP
#define CHANNEL_TG_TESTING_HPP

#include "channel_tg/td_client.hpp"
#include "core/channel/ichannel.hpp"
#include "core/config.hpp"

#include <aw/tobus/event_bus.hpp>

#include <algorithm>
#include <chrono>
#include <condition_variable>
#include <cstddef>
#include <cstdint>
#include <deque>
#include <functional>
#include <memory>
#include <mutex>
#include <optional>
#include <stop_token>
#include <string>
#include <utility>
#include <vector>

namespace aw::smlq_sfw::channel_tg {

/* Shows the tg://login link to the operator; returns the renderer's exit code, 0 meaning the QR was displayed. */
using qr_renderer_fn = std::function<int(const std::string&)>;

/* Which secret TDLib is waiting for; the channel itself never touches the console. */
enum class AuthCredential : std::uint8_t { code, password };

/** Asks the operator for a credential. Returns the answer as a whole line, or std::nullopt when no console is
 *  available (no stdin, EOF) or `stop` was requested. Must return promptly once `stop` requests it: TgChannel::stop()
 *  joins the thread that is blocked in this call. The value is never logged by the caller. */
using auth_input_fn = std::function<std::optional<std::string>(AuthCredential, std::stop_token)>;

} // namespace aw::smlq_sfw::channel_tg

namespace aw::smlq_sfw::channel_tg::testing {

/* Records every function the channel sends and replays scripted updates/responses; receive() blocks like the real
   client, so the receive loop runs unchanged. Thread-safe: the channel sends and receives from its own threads. */
class FakeTdClient final : public ITdClient {
public:
    void send(std::uint64_t request_id, td::td_api::object_ptr<td::td_api::Function> request) override {
        std::scoped_lock lock(m_);
        sent_.push_back(Sent{request_id, std::move(request)});
        cv_.notify_all();
    }

    [[nodiscard]] TdResponse receive(double timeout) override {
        std::unique_lock lock(m_);
        if (!cv_.wait_for(lock, std::chrono::duration<double>(timeout), [this]() { return !inbox_.empty(); })) {
            return {};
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

    /* Function ids of the sent requests, oldest first. */
    [[nodiscard]] std::vector<std::int32_t> sent_function_ids() const {
        std::scoped_lock lock(m_);
        std::vector<std::int32_t> ids;
        ids.reserve(sent_.size());
        for (const auto& s : sent_)
            ids.push_back(s.request->get_id());
        return ids;
    }

    /* Runs `inspect` on the first sent request of type Request; returns false when there is none. Runs under the
       fake's lock, so the reference is valid for the duration of the call only. */
    template <typename Request, typename Inspect>
    [[nodiscard]] bool with_request(Inspect&& inspect) const {
        std::scoped_lock lock(m_);
        for (const auto& s : sent_) {
            if (s.request->get_id() != Request::ID) continue;
            // NOLINTNEXTLINE(cppcoreguidelines-pro-type-static-cast-downcast)
            return std::forward<Inspect>(inspect)(static_cast<const Request&>(*s.request));
        }
        return false;
    }

    /* Blocks until a request with this function id was sent, or the timeout passes. */
    [[nodiscard]] bool wait_for_function(std::int32_t function_id, std::chrono::milliseconds timeout) {
        std::unique_lock lock(m_);
        return cv_.wait_for(lock, timeout, [&]() {
            return std::ranges::any_of(sent_, [&](const Sent& s) { return s.request->get_id() == function_id; });
        });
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
};

/*
 * Test-only seam. TgChannel is file-local, so unit tests drive its filter and dispatcher
 * through this interface with synthetic TDLib objects instead of a live ClientManager.
 */
class IChannelTestHooks {
public:
    virtual ~IChannelTestHooks() = default;

    /* Creates the client without starting threads, so hooks-driven tests can record requests. */
    virtual void open_client() = 0;
    virtual void set_self_user_id(core::UserId id) = 0;
    virtual void set_startup_time(std::chrono::system_clock::time_point tp) = 0;
    virtual void set_authorized(bool value) = 0;
    [[nodiscard]] virtual bool accept(const td::td_api::message& msg) const = 0;
    virtual void handle_update(td::td_api::object_ptr<td::td_api::Object> update) = 0;
    virtual void handle_response(std::uint64_t req_id, td::td_api::object_ptr<td::td_api::Object> result) = 0;
    [[nodiscard]] virtual bool authorized() const = 0;
    [[nodiscard]] virtual bool running() const = 0;
    [[nodiscard]] virtual core::UserId self_user_id() const = 0;
    [[nodiscard]] virtual std::size_t contact_count() const = 0;
    /* Replace the steady clock so tests can advance time deterministically. */
    virtual void set_clock(std::function<std::chrono::steady_clock::time_point()> clock) = 0;
    /* Consumes one outbound token; false when the global ceiling or a 429 cooldown blocks it. */
    [[nodiscard]] virtual bool outbound_allowed() = 0;
    /* Number of throttled requests dropped by send_request so far. */
    [[nodiscard]] virtual std::size_t dropped_outbound() const = 0;
};

struct TestChannel {
    std::unique_ptr<core::channel::IChannel> channel;
    IChannelTestHooks* hooks = nullptr; /* non-owning; valid while `channel` lives */
};

/* `qr_renderer` defaults to a no-op so no test ever starts a process; pass a fake to observe the auth flow.
   `auth_input` defaults to "no console" so no test ever reads stdin; a prompt reached by accident ends in a terminal
   auth failure instead of a hang. `td_client` defaults to an uninspectable FakeTdClient, never the real one; pass
   `[fake]() { return fake; }` and call hooks->open_client() to assert the requests the channel sends. */
TestChannel make_test_channel(
    std::shared_ptr<aw::tobus::IEventBus> bus, const core::TelegramConfig& config,
    std::shared_ptr<core::ITelemetry> telemetry = std::make_shared<core::ITelemetry>(),
    qr_renderer_fn qr_renderer = [](const std::string&) -> int { return 0; },
    auth_input_fn auth_input = [](AuthCredential, std::stop_token) -> std::optional<std::string> {
        return std::nullopt;
    },
    td_client_fn td_client = []() -> std::shared_ptr<ITdClient> { return std::make_shared<FakeTdClient>(); });

/* 16 lowercase hex chars; same generator the channel uses for inbound messages */
std::string make_trace_id_for_test();

} // namespace aw::smlq_sfw::channel_tg::testing

#endif // CHANNEL_TG_TESTING_HPP
