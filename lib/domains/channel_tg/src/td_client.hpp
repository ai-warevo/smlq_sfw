/** @file td_client.hpp ITdClient seam: send(request_id, function), receive(timeout) */

/* Private to channel_tg. The guard is hand-written: llvm-header-guard derives guards from include/ paths, which a
   header outside include/ does not have. */
#ifndef CHANNEL_TG_SRC_TD_CLIENT_HPP
#define CHANNEL_TG_SRC_TD_CLIENT_HPP

#include <cstdint>
#include <functional>
#include <memory>
#include <td/telegram/td_api.h>

namespace aw::smlq_sfw::channel_tg {

/* A TDLib update (request_id 0) or a response to a request. */
struct TdResponse {
    std::uint64_t request_id = 0;
    td::td_api::object_ptr<td::td_api::Object> object;
};

/** The one TDLib client a channel owns, as the channel sees it. Hides td::ClientManager so the adapter can be driven
 *  by a fake. `receive` blocks up to `timeout` seconds and returns a null object when nothing arrived. */
class ITdClient {
public:
    virtual ~ITdClient() = default;

    virtual void send(std::uint64_t request_id, td::td_api::object_ptr<td::td_api::Function> request) = 0;
    [[nodiscard]] virtual TdResponse receive(double timeout) = 0;
};

/* Creates the client when the channel starts; tests inject one that returns a fake. */
using td_client_fn = std::function<std::shared_ptr<ITdClient>()>;

/* Production client backed by td::ClientManager. */
std::shared_ptr<ITdClient> make_td_client();

} // namespace aw::smlq_sfw::channel_tg

#endif // CHANNEL_TG_SRC_TD_CLIENT_HPP
