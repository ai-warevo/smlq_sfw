aw_smlq_sfw__add_domain(platform
    SOURCES
        src/secret_string.cpp
    PLATFORM_SOURCES
        signal
        console_utf8
        process
        console_line
        terminal_echo
        private_dir
        env
        fd_stream
        wipe_memory
    TEST_SOURCES
        tests/platform_test.cpp
)

if(BUILD_TESTING AND NOT WIN32)
    # Helpers backed by poll()/posix_spawnp() are fail-closed stubs on Win32; their real behaviour is asserted here.
    target_sources(platform_tests PRIVATE tests/posix_test.cpp)
elseif(BUILD_TESTING)
    # The Win32 run_command (CreateProcessW) is asserted here with programs every Windows image has.
    target_sources(platform_tests PRIVATE tests/win32_test.cpp)
endif()
