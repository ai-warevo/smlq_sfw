aw_smlq_sfw__add_domain(channel_tg
    SOURCES
        src/inbound_policy.cpp
        src/outbound_limiter.cpp
        src/outbound_policy.cpp
        src/outbound_text.cpp
        src/prompt_thread.cpp
        src/request_tracker.cpp
        src/roster.cpp
        src/sender_limiter.cpp
        src/td_client.cpp
        src/tg_channel.cpp
        src/tg_channel_auth.cpp
        src/tg_channel_traffic.cpp
        src/token_bucket.cpp
    TEST_SOURCES
        tests/test_inbound_filter.cpp
        tests/test_inbound_policy.cpp
        tests/test_inbound_publish.cpp
        tests/test_auth.cpp
        tests/test_auth_prompt.cpp
        tests/test_limiters.cpp
        tests/test_outbound.cpp
        tests/test_outbound_policy.cpp
        tests/test_prompt_thread.cpp
        tests/test_ratelimit.cpp
        tests/test_roster.cpp
        tests/test_request_tracker.cpp
        tests/test_lifecycle.cpp
        tests/test_connection.cpp
    DEPS
        smlq_sfw::core
        aw::aw_tpl
        aw::aw_tobus
        fmt::fmt
        ctre::ctre
    PRIVATE_DEPS
        smlq_sfw::qr
        smlq_sfw::telemetry
        smlq_sfw::platform
        smlq_sfw::build_info
        Td::TdStatic
)

if(BUILD_TESTING AND NOT WIN32)
    # The session directory's mode is a POSIX fact; the Win32 half of platform::ensure_private_directory leaves ACLs alone.
    target_sources(channel_tg_tests PRIVATE tests/posix_test.cpp)
endif()
