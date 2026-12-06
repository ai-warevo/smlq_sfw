include_guard(GLOBAL)

# Appends to `sources` in the caller the host's twin of every OS primitive named in PLATFORM_SOURCES: one trio per
# <name>, exactly one of src/win32/<name>.cpp or src/posix/<name>.cpp, chosen by the host platform. The other twin
# is never built here, which is why a missing twin must fail the configure rather than the build.
function(aw_smlq_sfw__platform_sources out_var domain_name)
    if(WIN32)
        set(platform_dir win32)
    else()
        set(platform_dir posix)
    endif()
    foreach(name IN LISTS ARGN)
        set(twin "${CMAKE_CURRENT_SOURCE_DIR}/src/${platform_dir}/${name}.cpp")
        if(NOT EXISTS "${twin}")
            message(FATAL_ERROR "smlq_sfw: ${domain_name} lists '${name}' in PLATFORM_SOURCES, but ${twin} is missing")
        endif()
        list(APPEND twins "${twin}")
    endforeach()
    set(${out_var} "${twins}" PARENT_SCOPE)
endfunction()
