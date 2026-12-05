aw_smlq_sfw__add_domain(channel_tg
    SOURCES
        src/td_client.cpp
        src/tg_channel.cpp
    TEST_SOURCES
        tests/test_tg_channel.cpp
        tests/test_trace_id.cpp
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
        Td::TdStatic
)

if(BUILD_TESTING AND NOT WIN32)
    # The session directory's mode is a POSIX fact; the Win32 half of platform::ensure_private_directory leaves ACLs alone.
    target_sources(channel_tg_tests PRIVATE tests/posix_test.cpp)
endif()
