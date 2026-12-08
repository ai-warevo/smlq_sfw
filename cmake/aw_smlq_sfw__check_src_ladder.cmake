# The src/ ladder of one module, in script mode: `cmake -DSRC_DIR=<module>/src -DMODULE=<name>
# -DLAYERS=<layer;layer;...> -P cmake/aw_smlq_sfw__check_src_ladder.cmake`. The ordered layer list is the dependency
# order, and a file may include its own layer and the earlier ones only — the include is the edge, so a policy that
# reached into the class that composes it fails here, the way aw_smlq_sfw__check_domain_graph fails a link between
# modules. A file directly under src/ has no layer and fails too: every file belongs to one part of the module.
#
# Text only — no configure step, no toolchain, the same answer on every OS — and run by a target the module's
# CMakeLists.txt makes a dependency of its library, so a header-only edit is checked on the next build without a
# reconfigure.

if(NOT SRC_DIR OR NOT MODULE OR NOT LAYERS)
    message(FATAL_ERROR "smlq_sfw: check_src_ladder needs -DSRC_DIR=<dir>, -DMODULE=<name> and -DLAYERS=<layers>")
endif()

file(GLOB_RECURSE files LIST_DIRECTORIES false RELATIVE "${SRC_DIR}" "${SRC_DIR}/*.hpp" "${SRC_DIR}/*.cpp")
list(SORT files)

set(count 0)
foreach(relative IN LISTS files)
    if(NOT relative MATCHES "^([^/]+)/.+$")
        message(FATAL_ERROR
            "smlq_sfw: ${MODULE}/src/${relative} sits directly under src/; every file belongs to one layer: ${LAYERS}")
    endif()
    set(own "${CMAKE_MATCH_1}")
    list(FIND LAYERS "${own}" own_index)
    if(own_index LESS 0)
        message(FATAL_ERROR "smlq_sfw: ${MODULE}/src/${relative} is in '${own}', which is no ladder layer; "
                            "the ladder is: ${LAYERS}")
    endif()

    file(STRINGS "${SRC_DIR}/${relative}" lines)
    foreach(line IN LISTS lines)
        if(line MATCHES "^#include \"([A-Za-z0-9_]+)/")
            set(target "${CMAKE_MATCH_1}")
            list(FIND LAYERS "${target}" target_index)
            if(target_index GREATER own_index)
                math(EXPR upto "${own_index} + 1")
                list(SUBLIST LAYERS 0 ${upto} allowed)
                message(FATAL_ERROR
                    "smlq_sfw: ${MODULE}/src/${relative} (${own}) includes ${target}/ — a file may include its own "
                    "layer or an earlier one only: ${allowed}")
            endif()
        endif()
    endforeach()

    math(EXPR count "${count} + 1")
endforeach()

message(STATUS "smlq_sfw: ${MODULE} src ladder holds (${LAYERS}): ${count} files")
