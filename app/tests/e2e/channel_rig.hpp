/** @file channel_rig.hpp E2eChannel — the real TgChannel over the fake TDLib client, with the production Telemetry, a
    real SQLite conversation file and the writer, for a graph case. Test support, never public. */

/* Hand-written guard: llvm-header-guard only derives guards from include/ paths, which a test header does not have. */
#ifndef APP_TESTS_E2E_CHANNEL_RIG_HPP
#define APP_TESTS_E2E_CHANNEL_RIG_HPP

#include "harness.hpp"

#include "core/channel/ichannel.hpp"
#include "core/channel/queries.hpp"
#include "core/events/channel.hpp"
#include "core/storage/memory_store.hpp"

#include "fakes/channel.hpp"
#include "fakes/clock.hpp"
#include "fakes/log_capture.hpp"
#include "fakes/td_client.hpp"

#include "wiring/memory_writer.hpp"

#include <aw/tobus/transports/in_process_bus.hpp>
#include <aw/tobus/subscription.hpp>

#include <cstdint>
#include <memory>
#include <mutex>
#include <optional>
#include <string>
#include <vector>

#include "test_env.hpp"

namespace td_api = td::td_api;

namespace e2e {

namespace ctg = aw::smlq_sfw::channel_tg;
namespace ctg_test = aw::smlq_sfw::channel_tg::testing;

/* What a case pins about the session before its one action. The default is the catalog's ready husband chat: auto
   start, auth ready, the husband admitted, one contact loaded. A case that is about the allowlist or the login leaves
   the relevant part off and drives it itself. */
struct ChannelOptions {
    std::int64_t husband = kHusband;
    std::vector<std::int64_t> contacts{kContact};
    bool auto_ready = true;
    bool answer_contacts = true;
    bool start_writer = true;
    core::TelegramConfig config;
    core::MediaConfig media;
    ctg::auth_input_fn auth_input;
    std::shared_ptr<ctg_test::FakeClock> clock;
};

/* The graph's channel half: the production channel lifecycle over a scripted ITdClient, the in-process bus, the real
   Telemetry, a fresh SQLite file and the MemoryWriter. The constructor starts the channel and, unless a case opts out,
   authorizes it and names the catalog's chat and users. */
class E2eChannel {
public:
    explicit E2eChannel(ChannelOptions options = {});
    ~E2eChannel();
    E2eChannel(const E2eChannel&) = delete;
    E2eChannel& operator=(const E2eChannel&) = delete;

    [[nodiscard]] std::string metrics() const { return telemetry_->render(); }
    [[nodiscard]] double metric(std::string_view name, std::string_view labels = {}) const {
        return metric_value(metrics(), name, labels);
    }
    [[nodiscard]] ctg_test::LogCapture& log() { return log_; }
    [[nodiscard]] std::shared_ptr<ctg_test::FakeTdClient> td() const { return td_; }
    [[nodiscard]] std::shared_ptr<ctg_test::FakeClock> clock() const { return clock_; }
    [[nodiscard]] std::shared_ptr<core::IMemoryStore> store() const { return store_; }
    [[nodiscard]] std::shared_ptr<tel::Telemetry> telemetry() const { return telemetry_; }
    [[nodiscard]] std::shared_ptr<aw::tobus::InProcessBus> bus() const { return bus_; }
    [[nodiscard]] std::shared_ptr<core::channel::IChannelQueries> queries() const { return queries_; }
    [[nodiscard]] std::string db_path() const { return db_.path(); }
    [[nodiscard]] std::vector<core::channel::MessageReceivedEvent> published() const;
    [[nodiscard]] std::vector<core::channel::ChannelErrorEvent> errors() const;

    /* The session script, for a case that does not use the constructor's default. */
    void ready();
    void ready_again();
    void answer_contacts(std::vector<std::int64_t> ids);
    void reject_contacts(std::int32_t code, std::string message);
    void contact_change(std::int64_t user, bool contact);
    void push_auth_state(td_api::object_ptr<td_api::AuthorizationState> state);
    void stop_accepting();
    void send_command(std::int64_t chat, std::string text);
    void publish_send(std::int64_t chat, std::string text);
    void send_typing(std::int64_t chat);
    void respond_send_error(std::int32_t code, std::string text);
    void respond_send_query_error(std::int32_t code, std::string text);
    [[nodiscard]] std::size_t count_sent(std::int32_t function_id) const;

    /* Everything queued has been acted on and every resulting bus delivery has run. */
    void settle();
    void inject(td_api::object_ptr<td_api::message> message);
    /* Queues the update and waits for the receive loop only: a case whose first turn is held must still be able to
       deliver the next one without waiting for the bus to drain. */
    void inject_without_drain(td_api::object_ptr<td_api::message> message);
    /* Answers the oldest sendMessage with its provisional message, then delivers Telegram's final one through
       updateMessageSendSucceeded — the two-step outcome the channel's send tracker expects. */
    void respond_send(std::int64_t provisional, std::int64_t id, std::int32_t date, std::string text,
                      std::int64_t chat);

    [[nodiscard]] static td_api::object_ptr<td_api::message> message(std::int64_t chat, std::int64_t sender,
                                                                     std::string text, std::int64_t id,
                                                                     std::int32_t date = kServerTime,
                                                                     bool outgoing = false);
    void know_chat(std::int64_t chat, td_api::object_ptr<td_api::ChatType> type);
    void know_user(std::int64_t user, td_api::object_ptr<td_api::UserType> type = nullptr, bool contact = false);
    void respond_self();

private:
    /* Declared first, destroyed last: every other member's shutdown runs before the scratch directory goes. */
    smlq_test::ScratchDatabase db_{"e2e_channel"};
    /* The capture is declared before the channel, so the channel stops before the sink is dropped. */
    ctg_test::LogCapture log_;
    ChannelOptions options_;
    core::TelegramConfig config_;
    std::shared_ptr<tel::Telemetry> telemetry_;
    std::shared_ptr<aw::tobus::InProcessBus> bus_;
    std::shared_ptr<ctg_test::FakeTdClient> td_;
    std::shared_ptr<ctg_test::FakeClock> clock_;
    std::unique_ptr<core::channel::IChannel> channel_;
    std::shared_ptr<core::channel::IChannelQueries> queries_;
    std::optional<aw::tobus::Subscription> messages_;
    std::optional<aw::tobus::Subscription> error_sub_;
    std::shared_ptr<core::IMemoryStore> store_;
    std::shared_ptr<ChannelLlm> llm_;
    std::unique_ptr<aw::smlq_sfw::app::wiring::MemoryWriter> writer_;
    int send_error_seq_ = 0;
    mutable std::mutex mu_;
    std::vector<core::channel::MessageReceivedEvent> published_;
    std::vector<core::channel::ChannelErrorEvent> errors_;
};

} // namespace e2e

#endif // APP_TESTS_E2E_CHANNEL_RIG_HPP
