# Build metadata for --version and the CI smoke check: ./VERSION plus the configure-time toolchain. Generated
# into the build tree so nothing lands in the source directory; VERSION is already a CMAKE_CONFIGURE_DEPENDS.
set(SMLQ_SFW_VERSION "${PROJECT_VERSION}")
if(CMAKE_BUILD_TYPE)
    set(SMLQ_SFW_BUILD_TYPE "${CMAKE_BUILD_TYPE}")
else()
    set(SMLQ_SFW_BUILD_TYPE "Unspecified")
endif()
set(SMLQ_SFW_COMPILER_ID "${CMAKE_CXX_COMPILER_ID}")
set(SMLQ_SFW_COMPILER_VERSION "${CMAKE_CXX_COMPILER_VERSION}")
set(SMLQ_SFW_SYSTEM_NAME "${CMAKE_SYSTEM_NAME}")
set(SMLQ_SFW_SYSTEM_PROCESSOR "${CMAKE_SYSTEM_PROCESSOR}")
configure_file(build_info.hpp.in "${CMAKE_BINARY_DIR}/generated/app/build_info.hpp" @ONLY)

add_library(${PROJECT_NAME}_app STATIC
    src/app.cpp
    src/cli.cpp
    src/config_loader.cpp
    src/runtime.cpp
)
aw_smlq_sfw__warn(${PROJECT_NAME}_app)

target_include_directories(${PROJECT_NAME}_app
    PUBLIC
        "${CMAKE_CURRENT_SOURCE_DIR}/include"
        "${CMAKE_BINARY_DIR}/generated"
)

target_link_libraries(${PROJECT_NAME}_app
    PUBLIC
        smlq_sfw::core
        smlq_sfw::telemetry
        smlq_sfw::channel_tg
        smlq_sfw::brain
        fmt::fmt
        aw::aw_tpl
        aw::aw_tobus
    PRIVATE
        smlq_sfw::platform
)

add_executable(${PROJECT_NAME} main.cpp)
aw_smlq_sfw__warn(${PROJECT_NAME})
target_link_libraries(${PROJECT_NAME}
    PRIVATE
        ${PROJECT_NAME}_app
)

# Application-only project: only the executable is installed.
# No library install, no headers, no CMake package config.
install(TARGETS ${PROJECT_NAME}
    RUNTIME DESTINATION ${CMAKE_INSTALL_BINDIR}
)

if(BUILD_TESTING)
    add_executable(${PROJECT_NAME}_app_tests
        tests/app_test.cpp
        tests/cli_test.cpp
        tests/config_loader_test.cpp
    )
    aw_smlq_sfw__warn(${PROJECT_NAME}_app_tests)
    # platform is PRIVATE to the library, so the test header's two OS seams (env, captured stdout) need it here.
    target_link_libraries(${PROJECT_NAME}_app_tests
        PRIVATE
            ${PROJECT_NAME}_app
            smlq_sfw::platform
            Catch2::Catch2WithMain
    )
    catch_discover_tests(${PROJECT_NAME}_app_tests PROPERTIES RESOURCE_LOCK ${PROJECT_NAME}_app_tests LABELS app)

    # TDLib headers are private to channel_tg (PRIVATE_DEPS). This probe sees only the app and brain interfaces: it
    # compiles as long as td_api.h is out of their reach and stops with #error the moment a dependency leaks it, so
    # the build, the test below and clang-tidy all catch a regression. EXCLUDE_FROM_ALL keeps the normal build green.
    add_executable(${PROJECT_NAME}_tdlib_leak_probe EXCLUDE_FROM_ALL tests/tdlib_leak_probe.cpp)
    aw_smlq_sfw__warn(${PROJECT_NAME}_tdlib_leak_probe)
    target_link_libraries(${PROJECT_NAME}_tdlib_leak_probe
        PRIVATE
            ${PROJECT_NAME}_app
            smlq_sfw::brain
    )
    add_test(NAME tdlib_headers_are_private_to_channel_tg
        COMMAND ${CMAKE_COMMAND} --build ${CMAKE_BINARY_DIR} --target ${PROJECT_NAME}_tdlib_leak_probe --config $<CONFIG>
    )

    # The real executable must start with no config.json and no credentials: a missing runtime library or a
    # crash before main's first line fails here instead of in the production container. TDLib's static
    # initialiser prints a banner on exit, so only the first line is anchored, with no `$` (end of string).
    add_test(NAME ${PROJECT_NAME}_version_smoke COMMAND ${PROJECT_NAME} --version)
    set_tests_properties(${PROJECT_NAME}_version_smoke PROPERTIES
        PASS_REGULAR_EXPRESSION "^smlq_sfw ${PROJECT_VERSION}"
        LABELS app
    )
endif()
