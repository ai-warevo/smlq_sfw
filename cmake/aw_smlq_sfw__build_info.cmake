# `cmake -P`, run by the root CMakeLists.txt every time CMake configures (which every commit and `git add`
# trigger through CMAKE_CONFIGURE_DEPENDS): writes <generated>/smlq_sfw/build_info.hpp from
# cmake/build_info.hpp.in. configure_file rewrites the output only when its content changes, so a revision that did
# not move recompiles nothing. The SMLQ_SFW_* inputs are the -D arguments CMakeLists.txt passes.
#
# safe.directory: the dev container (docker/compose.local.yml) runs as root over a bind-mounted checkout, and git
# refuses a repository owned by someone else. Building the tree already executes its CMake, so reading its git
# metadata adds no trust; the exception is scoped to this one path and this one command, and never written to a
# config.

set(revision unknown)
if(SMLQ_SFW_GIT)
    set(git "${SMLQ_SFW_GIT}" -c "safe.directory=${SMLQ_SFW_SOURCE_DIR}")
    execute_process(COMMAND ${git} rev-parse --short HEAD
        WORKING_DIRECTORY "${SMLQ_SFW_SOURCE_DIR}" OUTPUT_VARIABLE out ERROR_QUIET RESULT_VARIABLE rc)
    if(rc EQUAL 0)
        string(STRIP "${out}" revision)
        # Exit status 1 means tracked files differ from HEAD; any other non-zero is an error, reported the same way
        # rather than as a clean revision that was not verified.
        execute_process(COMMAND ${git} diff --quiet HEAD --
            WORKING_DIRECTORY "${SMLQ_SFW_SOURCE_DIR}" ERROR_QUIET RESULT_VARIABLE rc)
        if(NOT rc EQUAL 0)
            string(APPEND revision "-dirty")
        endif()
    endif()
endif()
set(SMLQ_SFW_GIT_REVISION "${revision}")

configure_file("${SMLQ_SFW_SOURCE_DIR}/cmake/build_info.hpp.in"
    "${SMLQ_SFW_GENERATED_DIR}/smlq_sfw/build_info.hpp" @ONLY)
