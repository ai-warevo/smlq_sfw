include_guard(GLOBAL)

# Registers a domain's Catch2 binary from its TEST_SOURCES, under BUILD_TESTING only.
function(aw_smlq_sfw__add_domain_tests DOMAIN_NAME)
    cmake_parse_arguments(ARG "" "" "TEST_SOURCES;PRIVATE_DEPS" ${ARGN})

    add_executable(${DOMAIN_NAME}_tests ${ARG_TEST_SOURCES})
    aw_smlq_sfw__warn(${DOMAIN_NAME}_tests)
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
    # TMPDIR scopes those directories to this build tree: two trees (gcc and clang, asan beside a gate, a shared CI
    # runner) would otherwise write and delete the same /tmp/smlq_* paths at once. std::filesystem::temp_directory_path
    # reads TMPDIR on POSIX; on Windows it is ignored and the fixed names stay, which one tree per host already
    # handles. ponytail: a per-case unique directory in each fixture is the thorough form; this covers the real
    # collision without touching eight test files.
    catch_discover_tests(${DOMAIN_NAME}_tests PROPERTIES RESOURCE_LOCK ${DOMAIN_NAME}_tests LABELS ${DOMAIN_NAME}
        ENVIRONMENT "TMPDIR=${CMAKE_BINARY_DIR}/tmp")
    file(MAKE_DIRECTORY "${CMAKE_BINARY_DIR}/tmp")
endfunction()
