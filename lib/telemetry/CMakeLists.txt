aw_smlq_sfw__add_domain(telemetry
    SOURCES
        src/logger.cpp
        src/metrics.cpp
    TEST_SOURCES
        tests/telemetry_test.cpp
        tests/metrics_test.cpp
    DEPS
        smlq_sfw::core
        spdlog::spdlog
        fmt::fmt
        prometheus-cpp::pull
    PRIVATE_DEPS
        smlq_sfw::platform
)

if(BUILD_TESTING AND NOT WIN32)
    # The HTTP server is driven over a POSIX socket client; a Winsock twin could not be verified (todo 055).
    target_sources(telemetry_tests PRIVATE tests/metrics_http_test.cpp)
endif()
