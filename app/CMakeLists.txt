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
        Td::TdStatic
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
    catch_discover_tests(${PROJECT_NAME}_app_tests)
endif()
