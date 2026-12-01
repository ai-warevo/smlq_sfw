include_guard(GLOBAL)

# Register a domain static library and its Catch2 unit tests
function(aw_smlq_sfw__add_domain DOMAIN_NAME)
    cmake_parse_arguments(ARG "" "" "SOURCES;TEST_SOURCES;DEPS" ${ARGN})

    add_library(${DOMAIN_NAME} STATIC ${ARG_SOURCES})
    add_library(${PROJECT_NAME}::${DOMAIN_NAME} ALIAS ${DOMAIN_NAME})

    target_include_directories(${DOMAIN_NAME}
        PUBLIC
            "${CMAKE_CURRENT_SOURCE_DIR}/include"
    )

    if(ARG_DEPS)
        target_link_libraries(${DOMAIN_NAME}
            PUBLIC
                ${ARG_DEPS}
        )
    endif()

    if(BUILD_TESTING AND ARG_TEST_SOURCES)
        add_executable(${DOMAIN_NAME}_tests ${ARG_TEST_SOURCES})
        target_link_libraries(${DOMAIN_NAME}_tests
            PRIVATE
                ${PROJECT_NAME}::${DOMAIN_NAME}
                Catch2::Catch2WithMain
        )
        catch_discover_tests(${DOMAIN_NAME}_tests)
    endif()
endfunction()
