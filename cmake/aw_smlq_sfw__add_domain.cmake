include_guard(GLOBAL)

# Project warning flags for one first-party target. GCC/Clang get the classes the task loop decided on; MSVC gets
# the equivalent /W4 with /permissive- (non-standard extensions are errors, which is what C++23 needs on cl).
#
# Nothing here marks third-party includes SYSTEM on purpose: CMake treats the INTERFACE_INCLUDE_DIRECTORIES of every
# IMPORTED target as system by default (the SYSTEM property is true for imported targets, false for ours), and each
# dependency is an imported target — fmt::fmt, Catch2::Catch2, Td::TdStatic, aw::aw_tpl, … — so their headers never
# produce a warning under -Werror. A NO_SYSTEM_FROM_IMPORTED on a consumer would undo that; none is set.
function(aw_smlq_sfw__warn TARGET)
    if(MSVC)
        target_compile_options(${TARGET} PRIVATE /W4 /permissive-)
    else()
        target_compile_options(${TARGET} PRIVATE -Wall -Wextra -Wpedantic -Wshadow -Wconversion -Wsign-conversion)
    endif()
endfunction()

# Register a domain static library and its Catch2 unit tests
#   DEPS             public dependencies: their headers are part of this domain's interface
#   PRIVATE_DEPS     implementation-only: linked, but their include paths stop at this domain
#   PLATFORM_SOURCES OS primitives, one per trio: for each <name> exactly one of src/win32/<name>.cpp or
#                    src/posix/<name>.cpp is compiled, chosen by the host platform. The other twin is never
#                    built here, which is why a missing twin must fail the configure rather than the build.
function(aw_smlq_sfw__add_domain DOMAIN_NAME)
    cmake_parse_arguments(ARG "" "" "SOURCES;TEST_SOURCES;DEPS;PRIVATE_DEPS;PLATFORM_SOURCES" ${ARGN})

    set(domain_sources ${ARG_SOURCES})
    if(WIN32)
        set(platform_dir win32)
    else()
        set(platform_dir posix)
    endif()
    foreach(name IN LISTS ARG_PLATFORM_SOURCES)
        set(twin "${CMAKE_CURRENT_SOURCE_DIR}/src/${platform_dir}/${name}.cpp")
        if(NOT EXISTS "${twin}")
            message(FATAL_ERROR "smlq_sfw: ${DOMAIN_NAME} lists '${name}' in PLATFORM_SOURCES, but ${twin} is missing")
        endif()
        list(APPEND domain_sources "${twin}")
    endforeach()

    add_library(${DOMAIN_NAME} STATIC ${domain_sources})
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
        catch_discover_tests(${DOMAIN_NAME}_tests PROPERTIES RESOURCE_LOCK ${DOMAIN_NAME}_tests LABELS ${DOMAIN_NAME})
    endif()
endfunction()

# Fails configuration when the domain graph is not the layered shape AGENTS.md mandates. The layer is the first
# path component under lib/ — core, shared, infra or domains — and a module may link only the layers its own
# layer allows:
#
#   core     -> nothing smlq_sfw::
#   shared   -> nothing smlq_sfw::      (a leaf utility any layer may use)
#   infra    -> core, shared, infra     (an implementation behind a core interface; no bus)
#   domains  -> core, shared, infra     (a bus participant; never another domain)
#
# CMake links cyclic static libraries without complaint; the symptom of a broken rule is then a link-order bug, an
# ODR violation, or two domains quietly coupled without the bus, far from the cause. Only smlq_sfw::* links between
# registered domains count: third-party targets and tests are ignored.
#
# CMake has no nested functions, so the depth-first walk is split in two: _visit recurses over a target's edges and
# reports through the parent-scope variables `stack` and `done`.

# Sets ${out_var} in the caller to the registered domains `target` links.
function(aw_smlq_sfw__domain_edges out_var target)
    get_property(domains GLOBAL PROPERTY SMLQ_SFW_DOMAINS)
    get_target_property(links ${target} LINK_LIBRARIES)
    set(result "")
    foreach(link IN LISTS links)
        string(REPLACE "${PROJECT_NAME}::" "" bare "${link}")
        if(bare IN_LIST domains AND NOT bare STREQUAL "${target}")
            list(APPEND result "${bare}")
        endif()
    endforeach()
    set(${out_var} "${result}" PARENT_SCOPE)
endfunction()

# Sets ${out_var} in the caller to `target`'s layer: the directory name directly under lib/.
function(aw_smlq_sfw__domain_layer out_var target)
    get_target_property(dir ${target} SOURCE_DIR)
    file(RELATIVE_PATH rel "${PROJECT_SOURCE_DIR}/lib" "${dir}")
    string(REPLACE "/" ";" parts "${rel}")
    list(GET parts 0 layer)
    set(${out_var} "${layer}" PARENT_SCOPE)
endfunction()

# The smlq_sfw:: layers a module of layer `layer` may link.
function(aw_smlq_sfw__allowed_layers out_var layer)
    if(layer STREQUAL "core")
        set(allowed "")
    elseif(layer STREQUAL "shared")
        set(allowed "")
    elseif(layer STREQUAL "infra")
        set(allowed core shared infra)
    elseif(layer STREQUAL "domains")
        set(allowed core shared infra)
    else()
        message(FATAL_ERROR "smlq_sfw: '${layer}' is not a layer; a module under lib/ must sit in core, shared, infra or domains")
    endif()
    set(${out_var} "${allowed}" PARENT_SCOPE)
endfunction()

# Depth-first visit of `target`. `stack` is the current path (a repeated entry is a cycle), `done` the finished set.
# Both are propagated back to the caller, so the walk is a plain recursion over the parent-scope variables.
function(aw_smlq_sfw__visit_domain target stack done)
    if(target IN_LIST stack)
        list(FIND stack "${target}" start)
        list(SUBLIST stack ${start} -1 cycle)
        list(APPEND cycle "${target}")
        string(JOIN " -> " pretty ${cycle})
        message(FATAL_ERROR "smlq_sfw: cyclic domain dependency: ${pretty}")
    endif()
    if(NOT target IN_LIST done)
        list(APPEND stack "${target}")
        aw_smlq_sfw__domain_layer(layer "${target}")
        aw_smlq_sfw__allowed_layers(allowed "${layer}")
        aw_smlq_sfw__domain_edges(edges "${target}")
        foreach(edge IN LISTS edges)
            aw_smlq_sfw__domain_layer(edge_layer "${edge}")
            if(NOT edge_layer IN_LIST allowed)
                # `core` sits directly under lib/, so "core/core" would read as a stutter; nested layers read "domains/brain".
                if(layer STREQUAL "${target}")
                    set(where "${layer}")
                else()
                    set(where "${layer}/${target}")
                endif()
                if(allowed STREQUAL "")
                    set(rule "links no smlq_sfw:: module")
                else()
                    set(rule "links only: ${allowed}")
                endif()
                message(FATAL_ERROR "smlq_sfw: ${where} may not link ${edge_layer}/${edge}; a ${layer} module ${rule}")
            endif()
            aw_smlq_sfw__visit_domain("${edge}" "${stack}" "${done}")
        endforeach()
        list(POP_BACK stack)
        list(APPEND done "${target}")
    endif()
    return(PROPAGATE stack done)
endfunction()

function(aw_smlq_sfw__check_domain_graph)
    get_property(domains GLOBAL PROPERTY SMLQ_SFW_DOMAINS)
    foreach(domain IN LISTS domains)
        aw_smlq_sfw__visit_domain("${domain}" "" "")
    endforeach()
endfunction()
