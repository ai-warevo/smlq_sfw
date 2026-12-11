/** @file scripted_td_client.hpp ScriptedTdClient — the file-driven ITdClient the process harness runs in place of
    TDLib. Test support, never public. */

/* Hand-written guard: llvm-header-guard only derives guards from include/ paths, which a test header does not have. */
#ifndef APP_TESTS_E2E_SCRIPTED_TD_CLIENT_HPP
#define APP_TESTS_E2E_SCRIPTED_TD_CLIENT_HPP

#include "td/td_client.hpp"

#include <td/telegram/td_api.h>

#include <condition_variable>
#include <cstdint>
#include <deque>
#include <fstream>
#include <memory>
#include <mutex>
#include <string>
#include <thread>
#include <vector>

namespace e2e {

/* The process case's client: it answers the channel's startup requests from `SMLQ_E2E_SCENARIO`, publishes the
   scenario's chats, users, auth state and timed text messages, and appends every request to `SMLQ_E2E_TRACE` as one
   JSON object per line. The runner polls the trace; no assertion sleeps on a fixed delay. */
class ScriptedTdClient final : public aw::smlq_sfw::channel_tg::ITdClient {
public:
    ScriptedTdClient();
    ~ScriptedTdClient() override;
    ScriptedTdClient(const ScriptedTdClient&) = delete;
    ScriptedTdClient& operator=(const ScriptedTdClient&) = delete;

    void send(std::uint64_t request_id, td::td_api::object_ptr<td::td_api::Function> request) override;
    [[nodiscard]] aw::smlq_sfw::channel_tg::TdResponse receive(double timeout) override;

private:
    void push(td::td_api::object_ptr<td::td_api::Object> object, std::uint64_t request_id = 0);
    void trace(const td::td_api::Function& request);
    void drive();
    void respond_message(std::uint64_t request_id, std::int64_t chat, const std::string& text);

    std::mutex mutex_;
    std::condition_variable cv_;
    std::deque<aw::smlq_sfw::channel_tg::TdResponse> inbox_;
    std::ofstream trace_;
    std::thread driver_;
    bool stop_ = false;
    bool contacts_ready_ = false;
    std::int64_t next_provisional_ = 9000;
    std::int64_t next_final_ = 9001;

    struct Step {
        std::int64_t chat;
        std::int64_t id;
        std::int64_t sender;
        std::int32_t date;
        std::string text;
        int after_ms;
    };
    std::vector<Step> steps_;
    std::vector<std::int64_t> chats_;
    std::vector<std::int64_t> contacts_;
    std::int64_t self_ = 900;
    std::int64_t husband_ = 1000;
    std::int32_t unix_time_ = 1'700'000'000;
    bool authorize_ = true;
};

} // namespace e2e

#endif // APP_TESTS_E2E_SCRIPTED_TD_CLIENT_HPP
