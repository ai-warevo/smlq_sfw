include_guard(GLOBAL)

# The one entry point a domain's CMakeLists.txt reaches for. Each collaborator owns one responsibility:
#   aw_smlq_sfw__warn.cmake               compiler warning flags for one first-party target
#   aw_smlq_sfw__platform_sources.cmake   the host's twin of each PLATFORM_SOURCES primitive
#   aw_smlq_sfw__domain_tests.cmake       the Catch2 test binary behind BUILD_TESTING
#   aw_smlq_sfw__fuzz.cmake               the libFuzzer targets behind SMLQ_FUZZ
#   aw_smlq_sfw__check_domain_graph.cmake the layered-graph guard the root CMakeLists.txt runs last
# Every file is included once (include_guard GLOBAL), so the public names exist after this include alone.
include(aw_smlq_sfw__warn)
include(aw_smlq_sfw__platform_sources)
include(aw_smlq_sfw__domain_tests)
include(aw_smlq_sfw__fuzz)
include(aw_smlq_sfw__check_domain_graph)

# Register a domain static library and its Catch2 unit tests
#   DEPS             public dependencies: their headers are part of this domain's interface
#   PRIVATE_DEPS     implementation-only: linked, but their include paths stop at this domain
#   PLATFORM_SOURCES OS primitives, one per trio: for each <name> exactly one of src/win32/<name>.cpp or
#                    src/posix/<name>.cpp is compiled, chosen by the host platform. The other twin is never
#                    built here, which is why a missing twin must fail the configure rather than the build.
function(aw_smlq_sfw__add_domain DOMAIN_NAME)
    cmake_parse_arguments(ARG "" "" "SOURCES;TEST_SOURCES;DEPS;PRIVATE_DEPS;PLATFORM_SOURCES" ${ARGN})

    aw_smlq_sfw__platform_sources(platform_sources "${DOMAIN_NAME}" ${ARG_PLATFORM_SOURCES})
    add_library(${DOMAIN_NAME} STATIC ${ARG_SOURCES} ${platform_sources})

    add_library(${PROJECT_NAME}::${DOMAIN_NAME} ALIAS ${DOMAIN_NAME})
    aw_smlq_sfw__warn(${DOMAIN_NAME})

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

    # Recorded for aw_smlq_sfw__check_domain_graph(), which the root CMakeLists.txt calls once every domain exists.
    set_property(GLOBAL APPEND PROPERTY SMLQ_SFW_DOMAINS ${DOMAIN_NAME})

    if(BUILD_TESTING AND ARG_TEST_SOURCES)
        aw_smlq_sfw__add_domain_tests(${DOMAIN_NAME}
            TEST_SOURCES ${ARG_TEST_SOURCES}
            PRIVATE_DEPS ${ARG_PRIVATE_DEPS}
        )
    endif()
endfunction()
