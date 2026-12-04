#ifndef CHANNEL_TG_TESTING_HPP
#define CHANNEL_TG_TESTING_HPP

#include "core/channel/ichannel.hpp"
#include "core/config.hpp"

#include <aw/tobus/event_bus.hpp>
#include <td/telegram/td_api.h>

#include <chrono>
#include <cstddef>
#include <cstdint>
#include <functional>
#include <memory>
#include <string>

namespace aw::smlq_sfw::channel_tg {

/* Shows the tg://login link to the operator; returns the renderer's exit code, 0 meaning the QR was displayed. */
using qr_renderer_fn = std::function<int(const std::string&)>;

} // namespace aw::smlq_sfw::channel_tg

namespace aw::smlq_sfw::channel_tg::testing {

/*
 * Test-only seam. TgChannel is file-local, so unit tests drive its filter and dispatcher
 * through this interface with synthetic TDLib objects instead of a live ClientManager.
 */
class IChannelTestHooks {
public:
    virtual ~IChannelTestHooks() = default;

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

/* `qr_renderer` defaults to a no-op so no test ever starts a process; pass a fake to observe the auth flow. */
TestChannel make_test_channel(
    std::shared_ptr<aw::tobus::IEventBus> bus, const core::TelegramConfig& config,
    std::shared_ptr<core::ITelemetry> telemetry = std::make_shared<core::ITelemetry>(),
    qr_renderer_fn qr_renderer = [](const std::string&) -> int { return 0; });

/* 16 lowercase hex chars; same generator the channel uses for inbound messages */
std::string make_trace_id_for_test();

} // namespace aw::smlq_sfw::channel_tg::testing

#endif // CHANNEL_TG_TESTING_HPP
