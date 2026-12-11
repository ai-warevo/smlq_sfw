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

namespace ctg_test = aw::smlq_sfw::channel_tg::testing;

/* The graph's channel half: the production channel lifecycle over a scripted ITdClient, the in-process bus, the real
   Telemetry, a fresh SQLite file and the MemoryWriter. The constructor starts and authorizes the channel, names the
   catalog's chat and users, and leaves the session ready for a case's one action. */
class E2eChannel {
public:
    E2eChannel();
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

private:
    void authorize();
    void respond_self();
    void load_contacts(const std::vector<std::int64_t>& ids);

    /* Declared first, destroyed last: every other member's shutdown runs before the scratch directory goes. */
    smlq_test::ScratchDatabase db_{"e2e_channel"};
    /* The capture is declared before the channel, so the channel stops before the sink is dropped. */
    ctg_test::LogCapture log_;
    std::shared_ptr<tel::Telemetry> telemetry_;
    std::shared_ptr<aw::tobus::InProcessBus> bus_;
    std::shared_ptr<ctg_test::FakeTdClient> td_;
    std::shared_ptr<ctg_test::FakeClock> clock_;
    std::unique_ptr<core::channel::IChannel> channel_;
    std::shared_ptr<core::channel::IChannelQueries> queries_;
    std::optional<aw::tobus::Subscription> messages_;
    std::shared_ptr<core::IMemoryStore> store_;
    std::shared_ptr<ChannelLlm> llm_;
    std::unique_ptr<aw::smlq_sfw::app::wiring::MemoryWriter> writer_;
    mutable std::mutex mu_;
    std::vector<core::channel::MessageReceivedEvent> published_;
};

} // namespace e2e

#endif // APP_TESTS_E2E_CHANNEL_RIG_HPP
