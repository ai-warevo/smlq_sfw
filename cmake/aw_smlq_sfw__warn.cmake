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
