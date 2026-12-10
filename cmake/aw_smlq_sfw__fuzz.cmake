include_guard(GLOBAL)

# Registers one libFuzzer target from a module's own tests/fuzz/ tree, under SMLQ_FUZZ only:
#
#   aw_smlq_sfw__add_fuzz_target(<module> <name>
#       SOURCE   tests/fuzz/<name>_fuzz.cpp
#       CORPUS   tests/fuzz/corpus/<name>
#       [MAX_LEN <bytes>]
#       [DEPS    <extra link targets>])
#
# The corpus is checked at configure time: a target with no seed file would otherwise start from nothing and never
# reach the shapes the parser must reject. The executable is EXCLUDE_FROM_ALL and lands in <build>/fuzz/bin, together
# with every other target: `make fuzz` names it from <build>/fuzz-targets.txt, written by
# aw_smlq_sfw__finalize_fuzz_targets(), so the Makefile knows no target names and a new target needs no Makefile edit.
#
# MAX_LEN bounds the fuzzer's own input growth. libFuzzer defaults to 4096 bytes; a target whose boundary sits above
# that (the 4096-unit Telegram split) sets it larger, and a target whose parser must not be handed megabytes can keep
# the default.
function(aw_smlq_sfw__add_fuzz_target MODULE_NAME TARGET_NAME)
    if(NOT SMLQ_FUZZ)
        return()
    endif()
    cmake_parse_arguments(ARG "" "SOURCE;CORPUS;MAX_LEN" "DEPS" ${ARGN})

    if(NOT ARG_SOURCE OR NOT ARG_CORPUS)
        message(FATAL_ERROR "smlq_sfw: the ${MODULE_NAME} fuzz target ${TARGET_NAME} needs SOURCE and CORPUS")
    endif()
    get_filename_component(corpus "${ARG_CORPUS}" ABSOLUTE BASE_DIR "${CMAKE_CURRENT_SOURCE_DIR}")
    if(NOT IS_DIRECTORY "${corpus}")
        message(FATAL_ERROR "smlq_sfw: ${corpus} is not a seed corpus directory")
    endif()
    file(GLOB seeds "${corpus}/*")
    if(NOT seeds)
        message(FATAL_ERROR "smlq_sfw: ${corpus} holds no seed file; a fuzz target starts from a corpus")
    endif()

    set(target "${MODULE_NAME}_${TARGET_NAME}_fuzz")
    add_executable(${target} EXCLUDE_FROM_ALL "${ARG_SOURCE}")
    aw_smlq_sfw__warn(${target})
    set_target_properties(${target} PROPERTIES RUNTIME_OUTPUT_DIRECTORY "${CMAKE_BINARY_DIR}/fuzz/bin")
    # The target sees its module's private src/ headers the way the module's tests do; the parser it drives is not
    # part of the module's public include/ tree.
    target_include_directories(${target} PRIVATE
        "${CMAKE_CURRENT_SOURCE_DIR}/src"
        "${CMAKE_CURRENT_SOURCE_DIR}/tests"
    )
    target_link_libraries(${target} PRIVATE
        ${PROJECT_NAME}::${MODULE_NAME}
        ${ARG_DEPS}
    )
    # The compile side is the preset's (the library objects must be instrumented too, not only this one file); this
    # adds the fuzzer's main, which only the executable may carry.
    target_link_options(${target} PRIVATE -fsanitize=fuzzer,address,undefined)

    set_property(GLOBAL APPEND PROPERTY SMLQ_SFW_FUZZ_TARGETS "${target}|${corpus}|${ARG_MAX_LEN}")
endfunction()

# Writes <build>/fuzz-targets.txt for `make fuzz`: `<target>|<corpus>|<max-len or empty>`, one line per target. Run by
# the root CMakeLists.txt after every module has registered its own.
function(aw_smlq_sfw__finalize_fuzz_targets)
    if(NOT SMLQ_FUZZ)
        return()
    endif()
    get_property(targets GLOBAL PROPERTY SMLQ_SFW_FUZZ_TARGETS)
    if(NOT targets)
        message(FATAL_ERROR "smlq_sfw: SMLQ_FUZZ is on, but no module registered a fuzz target")
    endif()
    set(manifest "")
    foreach(entry IN LISTS targets)
        string(REPLACE "|" ";" fields "${entry}")
        list(GET fields 0 target)
        list(GET fields 1 corpus)
        list(GET fields 2 max_len)
        string(APPEND manifest
            "${CMAKE_BINARY_DIR}/fuzz/bin/${target}${CMAKE_EXECUTABLE_SUFFIX}|${corpus}|${max_len}\n")
    endforeach()
    file(WRITE "${CMAKE_BINARY_DIR}/fuzz-targets.txt" "${manifest}")
endfunction()
