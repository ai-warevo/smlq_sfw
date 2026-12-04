add_library(${PROJECT_NAME}_app STATIC
    src/app.cpp
    src/config_loader.cpp
    src/env.cpp
)

target_include_directories(${PROJECT_NAME}_app
    PUBLIC
        "${CMAKE_CURRENT_SOURCE_DIR}/include"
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
    add_executable(${PROJECT_NAME}_app_tests tests/app_test.cpp tests/env_test.cpp tests/config_loader_test.cpp)
    target_link_libraries(${PROJECT_NAME}_app_tests
        PRIVATE
            ${PROJECT_NAME}_app
            Catch2::Catch2WithMain
    )
    catch_discover_tests(${PROJECT_NAME}_app_tests PROPERTIES RESOURCE_LOCK ${PROJECT_NAME}_app_tests LABELS app)

    # TDLib headers are private to channel_tg (PRIVATE_DEPS). This probe sees only the app and brain interfaces: it
    # compiles as long as td_api.h is out of their reach and stops with #error the moment a dependency leaks it, so
    # the build, the test below and clang-tidy all catch a regression. EXCLUDE_FROM_ALL keeps the normal build green.
    add_executable(${PROJECT_NAME}_tdlib_leak_probe EXCLUDE_FROM_ALL tests/tdlib_leak_probe.cpp)
    target_link_libraries(${PROJECT_NAME}_tdlib_leak_probe
        PRIVATE
            ${PROJECT_NAME}_app
            smlq_sfw::brain
    )
    add_test(NAME tdlib_headers_are_private_to_channel_tg
        COMMAND ${CMAKE_COMMAND} --build ${CMAKE_BINARY_DIR} --target ${PROJECT_NAME}_tdlib_leak_probe --config $<CONFIG>
    )
endif()
