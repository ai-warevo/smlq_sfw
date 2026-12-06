include_guard(GLOBAL)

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
