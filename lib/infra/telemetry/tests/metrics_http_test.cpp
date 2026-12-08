/** @file metrics_http_test.cpp The one telemetry test that talks to the HTTP server over a real socket.
    POSIX-only: CMake compiles it only where the POSIX half of lib/platform is built, so a Windows build carries no
    Winsock copy of this client that no test run has ever exercised. The three portable cases in metrics_test.cpp
    run on both hosts. */
#include "telemetry/metrics.hpp"

#include <catch2/catch_test_macros.hpp>

#include <arpa/inet.h>
#include <array>
#include <cstdint>
#include <netinet/in.h>
#include <string>
#include <sys/socket.h>
#include <unistd.h>

namespace core = aw::smlq_sfw::core;
namespace tel = aw::smlq_sfw::telemetry;

namespace {

bool has(const std::string& text, const std::string& needle) {
    return text.contains(needle);
}

/* bind and connect take a sockaddr*: the POSIX API has no typed way to pass a sockaddr_in. */
sockaddr* as_sockaddr(sockaddr_in& addr) {
    // NOLINTNEXTLINE(cppcoreguidelines-pro-type-reinterpret-cast) — the cast the POSIX socket API requires
    return reinterpret_cast<sockaddr*>(&addr);
}

/* Asks the kernel for a free loopback port. */
int free_port() {
    const int fd = ::socket(AF_INET, SOCK_STREAM, 0);
    REQUIRE(fd >= 0);
    sockaddr_in addr{};
    addr.sin_family = AF_INET;
    addr.sin_addr.s_addr = htonl(INADDR_LOOPBACK);
    socklen_t len = sizeof(addr);
    REQUIRE(::bind(fd, as_sockaddr(addr), len) == 0);
    REQUIRE(::getsockname(fd, as_sockaddr(addr), &len) == 0);
    ::close(fd);
    return ntohs(addr.sin_port);
}

/* Minimal HTTP/1.0 GET: returns the whole response, headers included. */
std::string http_get(int port, const std::string& path) {
    const int fd = ::socket(AF_INET, SOCK_STREAM, 0);
    REQUIRE(fd >= 0);
    sockaddr_in addr{};
    addr.sin_family = AF_INET;
    addr.sin_port = htons(static_cast<std::uint16_t>(port));
    addr.sin_addr.s_addr = htonl(INADDR_LOOPBACK);
    REQUIRE(::connect(fd, as_sockaddr(addr), sizeof(addr)) == 0);
    const std::string req = "GET " + path + " HTTP/1.0\r\nHost: x\r\n\r\n";
    REQUIRE(::send(fd, req.data(), req.size(), 0) == static_cast<ssize_t>(req.size()));
    std::string out;
    std::array<char, 4096> buf{};
    for (ssize_t n = 0; (n = ::recv(fd, buf.data(), buf.size(), 0)) > 0;) {
        out.append(buf.data(), static_cast<std::size_t>(n));
    }
    ::close(fd);
    return out;
}

} // namespace

TEST_CASE("telemetry: /health and /metrics are served over HTTP", "[telemetry][http]") {
    const int port = free_port();
    auto created = tel::Telemetry::create("127.0.0.1:" + std::to_string(port));
    REQUIRE(created.has_value());
    auto& telemetry = **created;

    /* What the container health check greps for. */
    REQUIRE(has(http_get(port, "/health"), "tg_health_authorized 0\n"));
    telemetry.set_authorized(true);
    REQUIRE(has(http_get(port, "/health"), "tg_health_authorized 1\n"));

    telemetry.message_received(core::ReceiveStatus::accepted);
    telemetry.llm_request(core::LlmStatus::ok);
    const auto metrics = http_get(port, "/metrics");
    REQUIRE(has(metrics, R"(tg_messages_received_total{status="accepted"} 1)"));
    REQUIRE(has(metrics, R"(llm_requests_total{status="ok"} 1)"));
    REQUIRE(has(metrics, "tg_health_authorized 1\n"));
    /* /health carries gauges only — the LLM gauge among them, for an operator who asks since when the model
       last answered. */
    const auto health = http_get(port, "/health");
    REQUIRE_FALSE(has(health, "tg_messages_received_total"));
    REQUIRE_FALSE(has(health, "llm_requests_total"));
    REQUIRE_FALSE(has(health, "llm_health_last_ok_timestamp_seconds 0\n"));
}
