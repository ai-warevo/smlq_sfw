include_guard(GLOBAL)

# Register a domain static library and its Catch2 unit tests
#   DEPS          public dependencies: their headers are part of this domain's interface
#   PRIVATE_DEPS  implementation-only: linked, but their include paths stop at this domain
function(aw_smlq_sfw__add_domain DOMAIN_NAME)
    cmake_parse_arguments(ARG "" "" "SOURCES;TEST_SOURCES;DEPS;PRIVATE_DEPS" ${ARGN})

    add_library(${DOMAIN_NAME} STATIC ${ARG_SOURCES})
    add_library(${PROJECT_NAME}::${DOMAIN_NAME} ALIAS ${DOMAIN_NAME})

    target_include_directories(${DOMAIN_NAME}
        PUBLIC
            "${CMAKE_CURRENT_SOURCE_DIR}/include"
        PRIVATE
            "${CMAKE_CURRENT_SOURCE_DIR}/src"
    )

    if(ARG_DEPS OR ARG_PRIVATE_DEPS)
        target_link_libraries(${DOMAIN_NAME}
            PUBLIC
                ${ARG_DEPS}
            PRIVATE
                ${ARG_PRIVATE_DEPS}
        )
    endif()

    if(BUILD_TESTING AND ARG_TEST_SOURCES)
        add_executable(${DOMAIN_NAME}_tests ${ARG_TEST_SOURCES})
        # Unit tests exercise the domain's private headers (src/, tests/), which need the private deps' headers.
        target_include_directories(${DOMAIN_NAME}_tests
            PRIVATE
                "${CMAKE_CURRENT_SOURCE_DIR}/src"
                "${CMAKE_CURRENT_SOURCE_DIR}/tests"
        )
        target_link_libraries(${DOMAIN_NAME}_tests
            PRIVATE
                ${PROJECT_NAME}::${DOMAIN_NAME}
                ${ARG_PRIVATE_DEPS}
                Catch2::Catch2WithMain
        )
        # One RESOURCE_LOCK per binary: its cases share fixed temp directories, so they never overlap, but binaries run side by side.
        catch_discover_tests(${DOMAIN_NAME}_tests PROPERTIES RESOURCE_LOCK ${DOMAIN_NAME}_tests LABELS ${DOMAIN_NAME})
    endif()
endfunction()
