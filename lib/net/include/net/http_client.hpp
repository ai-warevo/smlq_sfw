#ifndef NET_HTTP_CLIENT_HPP
#define NET_HTTP_CLIENT_HPP

#include "core/types.hpp"

#include <memory>
#include <string>
#include <string_view>

namespace aw::smlq_sfw::net {

struct HttpResponse {
    int status_code = 0;
    std::string body;
};

struct HttpRequest {
    std::string url;
    std::string method = "GET";
    std::string body;
    int timeout_ms = 30000;
};

class HttpClient {
public:
    /* TODO: libcurl RAII wrapper with connect/total timeouts and 4xx/5xx error mapping
    Task<HttpResponse> request(const HttpRequest& req); */
};

} // namespace aw::smlq_sfw::net

#endif // NET_HTTP_CLIENT_HPP
