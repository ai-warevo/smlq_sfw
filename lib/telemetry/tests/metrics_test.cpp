#include "telemetry/metrics.hpp"

#include <catch2/catch_test_macros.hpp>

#include <arpa/inet.h>
#include <array>
#include <chrono>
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

/* Asks the kernel for a free loopback port; POSIX-only like the rest of the suite's socket users. */
int free_port() {
    const int fd = ::socket(AF_INET, SOCK_STREAM, 0);
    REQUIRE(fd >= 0);
    sockaddr_in addr{};
    addr.sin_family = AF_INET;
    addr.sin_addr.s_addr = htonl(INADDR_LOOPBACK);
    socklen_t len = sizeof(addr);
    REQUIRE(::bind(fd, reinterpret_cast<sockaddr*>(&addr), len) == 0);
    REQUIRE(::getsockname(fd, reinterpret_cast<sockaddr*>(&addr), &len) == 0);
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
    REQUIRE(::connect(fd, reinterpret_cast<sockaddr*>(&addr), sizeof(addr)) == 0);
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
    const auto metrics = http_get(port, "/metrics");
    REQUIRE(has(metrics, R"(tg_messages_received_total{status="accepted"} 1)"));
    REQUIRE(has(metrics, "tg_health_authorized 1\n"));
    /* /health carries gauges only. */
    REQUIRE_FALSE(has(http_get(port, "/health"), "tg_messages_received_total"));
}

TEST_CASE("telemetry: health state tracks auth and message times", "[telemetry][health]") {
    tel::HealthState health;
    REQUIRE_FALSE(health.authorized());
    REQUIRE(health.last_received() == 0);
    REQUIRE(health.last_sent() == 0);

    health.set_authorized(true);
    health.stamp_received();
    REQUIRE(health.authorized());
    REQUIRE(health.last_received() > 0);
    REQUIRE(health.last_sent() == 0);
}

TEST_CASE("telemetry: metrics expose bounded status labels and health gauges", "[telemetry][metrics]") {
    auto created = tel::Telemetry::create("127.0.0.1:0");
    REQUIRE(created.has_value());
    auto& telemetry = **created;

    SECTION("series exist at zero before any traffic, health starts unauthorized") {
        const auto text = telemetry.render();
        REQUIRE(has(text, R"(tg_messages_received_total{status="accepted"} 0)"));
        REQUIRE(has(text, R"(tg_messages_received_total{status="filtered"} 0)"));
        REQUIRE(has(text, R"(tg_messages_sent_total{status="ok"} 0)"));
        REQUIRE(has(text, R"(tg_messages_sent_total{status="error"} 0)"));
        REQUIRE(has(text, R"(tg_messages_sent_total{status="dropped"} 0)"));
        REQUIRE(has(text, "tg_health_authorized 0\n"));
        REQUIRE(has(text, "tg_health_last_received_timestamp_seconds 0\n"));
    }

    SECTION("events move counters, histogram and health") {
        telemetry.set_authorized(true);
        telemetry.message_received(core::ReceiveStatus::accepted);
        telemetry.message_received(core::ReceiveStatus::filtered);
        telemetry.message_sent(core::SendStatus::ok);
        telemetry.message_sent(core::SendStatus::error);
        telemetry.observe_processing(std::chrono::milliseconds(20));

        const auto text = telemetry.render();
        REQUIRE(has(text, R"(tg_messages_received_total{status="accepted"} 1)"));
        REQUIRE(has(text, R"(tg_messages_received_total{status="filtered"} 1)"));
        REQUIRE(has(text, R"(tg_messages_sent_total{status="ok"} 1)"));
        REQUIRE(has(text, R"(tg_messages_sent_total{status="error"} 1)"));
        REQUIRE(has(text, "tg_message_processing_seconds_count 1"));
        REQUIRE(has(text, R"(tg_message_processing_seconds_bucket{le="0.025"} 1)"));
        REQUIRE(has(text, "tg_health_authorized 1\n"));
        REQUIRE_FALSE(has(text, "tg_health_last_received_timestamp_seconds 0\n"));
        REQUIRE_FALSE(has(text, "tg_health_last_sent_timestamp_seconds 0\n"));
        REQUIRE(telemetry.health().authorized());

        telemetry.set_authorized(false);
        REQUIRE(has(telemetry.render(), "tg_health_authorized 0\n"));
    }

    SECTION("no chat or user identifiers appear in any label") {
        telemetry.message_received(core::ReceiveStatus::accepted);
        const auto text = telemetry.render();
        REQUIRE_FALSE(has(text, "chat"));
        REQUIRE_FALSE(has(text, "user"));
    }
}

TEST_CASE("telemetry: unusable bind address is a config error", "[telemetry][metrics]") {
    auto created = tel::Telemetry::create("not-an-address");
    REQUIRE_FALSE(created.has_value());
    REQUIRE(created.error().code == core::ErrorCode::config_invalid);
}
