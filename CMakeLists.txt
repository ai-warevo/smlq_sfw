cmake_minimum_required(VERSION 4.3)

set_property(DIRECTORY APPEND PROPERTY CMAKE_CONFIGURE_DEPENDS "${CMAKE_CURRENT_SOURCE_DIR}/VERSION")
file(READ "${CMAKE_CURRENT_SOURCE_DIR}/VERSION" PROJECT_VERSION)
string(STRIP "${PROJECT_VERSION}" PROJECT_VERSION)

project(smlq_sfw VERSION ${PROJECT_VERSION} LANGUAGES CXX)

set(CMAKE_CXX_STANDARD 23)
set(CMAKE_CXX_STANDARD_REQUIRED ON)
set(CMAKE_CXX_EXTENSIONS OFF)

# No first-party C++ modules: without this CMake runs a dependency scan on every TU and doubles compile time.
set(CMAKE_CXX_SCAN_FOR_MODULES OFF)

# Warnings are errors where a warning must fail the build rather than scroll past: in CI (the same $CI signal
# make lint reads). Locally they stay warnings so a half-finished edit still configures and compiles; a preset
# or -D pins it either way. The default is computed before option() so an explicit value wins over $CI: option()
# creates the cache entry only when absent, so what it reads below is the operator's -D, never a stale default.
if(DEFINED ENV{CI})
    set(_smlq_warnings_default ON)
else()
    set(_smlq_warnings_default OFF)
endif()
option(SMLQ_WARNINGS_AS_ERRORS "Treat compiler warnings as errors" ${_smlq_warnings_default})
if(SMLQ_WARNINGS_AS_ERRORS)
    # Initialises COMPILE_WARNING_AS_ERROR on every target defined afterwards: -Werror on GCC/Clang, /WX on MSVC.
    set(CMAKE_COMPILE_WARNING_AS_ERROR ON)
endif()
unset(_smlq_warnings_default)

# GNU ld needs minutes per TDLib-linked binary, lld under a second. Debug only: release artifacts keep their linker.
# GCC finds ld.lld only through -B.
find_program(SMLQ_SFW_LLD ld.lld HINTS /usr/lib/llvm-22/bin)
if(SMLQ_SFW_LLD AND NOT MSVC)
    cmake_path(GET SMLQ_SFW_LLD PARENT_PATH SMLQ_SFW_LLD_DIR)
    add_link_options("$<$<CONFIG:Debug>:-fuse-ld=lld>" "$<$<CONFIG:Debug>:-B${SMLQ_SFW_LLD_DIR}>")
elseif(NOT MSVC)
    message(WARNING "ld.lld not found: Debug links fall back to the default linker (minutes per TDLib binary)")
endif()

# Ninja does not know clang-tidy reads .clang-tidy. Putting its hash on the command line re-lints every TU when it changes.
if(CMAKE_CXX_CLANG_TIDY)
    set_property(DIRECTORY APPEND PROPERTY CMAKE_CONFIGURE_DEPENDS "${CMAKE_CURRENT_SOURCE_DIR}/.clang-tidy")
    file(SHA256 "${CMAKE_CURRENT_SOURCE_DIR}/.clang-tidy" SMLQ_SFW_TIDY_HASH)
    add_compile_definitions(SMLQ_SFW_CLANG_TIDY_CONFIG=${SMLQ_SFW_TIDY_HASH})
endif()

list(APPEND CMAKE_MODULE_PATH "${CMAKE_CURRENT_SOURCE_DIR}/cmake")

include(CTest)
include(GNUInstallDirs)
include(aw_smlq_sfw__add_domain)

find_package(aw_tpl REQUIRED)
find_package(aw_tobus REQUIRED)
find_package(Td CONFIG REQUIRED)
find_package(fmt REQUIRED)
find_package(spdlog REQUIRED)
find_package(nlohmann_json REQUIRED)
find_package(prometheus-cpp REQUIRED)
find_package(ctre REQUIRED)
find_package(CURL REQUIRED)
if(BUILD_TESTING)
    find_package(Catch2 REQUIRED)
    include(Catch)
endif()

# The build's identity — smlq_sfw/build_info.hpp, reached through smlq_sfw::build_info — is what `--version`, the
# start-up record and TDLib's application_version_ name the build by. It is written on every build, not at
# configure time: the revision moves with every commit, and a configure-time SHA would be one commit stale until
# the next reconfigure. Every consumer links the interface target, which carries the include directory and the
# ordering (the header exists before any of its includers compile).
find_package(Git QUIET)
if(CMAKE_BUILD_TYPE)
    set(SMLQ_SFW_BUILD_TYPE "${CMAKE_BUILD_TYPE}")
else()
    set(SMLQ_SFW_BUILD_TYPE "Unspecified")
endif()
add_custom_target(smlq_sfw_write_build_info ALL
    COMMAND ${CMAKE_COMMAND}
        "-DSMLQ_SFW_SOURCE_DIR=${CMAKE_CURRENT_SOURCE_DIR}"
        "-DSMLQ_SFW_GENERATED_DIR=${CMAKE_BINARY_DIR}/generated"
        "-DSMLQ_SFW_GIT=${GIT_EXECUTABLE}"
        "-DSMLQ_SFW_VERSION=${PROJECT_VERSION}"
        "-DSMLQ_SFW_BUILD_TYPE=${SMLQ_SFW_BUILD_TYPE}"
        "-DSMLQ_SFW_COMPILER_ID=${CMAKE_CXX_COMPILER_ID}"
        "-DSMLQ_SFW_COMPILER_VERSION=${CMAKE_CXX_COMPILER_VERSION}"
        "-DSMLQ_SFW_SYSTEM_NAME=${CMAKE_SYSTEM_NAME}"
        "-DSMLQ_SFW_SYSTEM_PROCESSOR=${CMAKE_SYSTEM_PROCESSOR}"
        -P "${CMAKE_CURRENT_SOURCE_DIR}/cmake/aw_smlq_sfw__build_info.cmake"
    COMMENT "Writing smlq_sfw/build_info.hpp"
    VERBATIM
)
add_library(smlq_sfw_build_info INTERFACE)
add_library(${PROJECT_NAME}::build_info ALIAS smlq_sfw_build_info)
target_include_directories(smlq_sfw_build_info INTERFACE "${CMAKE_BINARY_DIR}/generated")
add_dependencies(smlq_sfw_build_info smlq_sfw_write_build_info)

add_subdirectory(lib/core)
add_subdirectory(lib/shared/platform)
add_subdirectory(lib/shared/qr)
add_subdirectory(lib/infra/telemetry)
add_subdirectory(lib/infra/llm)
add_subdirectory(lib/domains/channel_tg)
add_subdirectory(lib/domains/brain)
add_subdirectory(app)

# Every domain is registered now: refuse a cyclic or core-backwards graph before anything is built.
aw_smlq_sfw__check_domain_graph()
