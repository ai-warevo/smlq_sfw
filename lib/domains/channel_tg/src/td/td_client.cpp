/** @file td_client.cpp td::ClientManager behind ITdClient — the only TU including td/telegram/Client.h */

#include "td/td_client.hpp"

#include <td/telegram/Client.h>

/* The only translation unit that includes td/telegram/Client.h: everything else in the domain talks to ITdClient. */

namespace td_api = td::td_api;

namespace aw::smlq_sfw::channel_tg {

namespace {

class TdClientManager final : public ITdClient {
public:
    void send(std::uint64_t request_id, td_api::object_ptr<td_api::Function> request) override {
        manager_.send(client_id_, request_id, std::move(request));
    }

    [[nodiscard]] TdResponse receive(double timeout) override {
        auto response = manager_.receive(timeout);
        return TdResponse{response.request_id, std::move(response.object)};
    }

private:
    td::ClientManager manager_;
    td::ClientManager::ClientId client_id_ = manager_.create_client_id();
};

} // namespace

std::shared_ptr<ITdClient> make_td_client() {
    /* Verbosity first, so nothing the manager prints at construction is louder than asked for. */
    td::ClientManager::execute(td_api::make_object<td_api::setLogVerbosityLevel>(1));
    return std::make_shared<TdClientManager>();
}

} // namespace aw::smlq_sfw::channel_tg
