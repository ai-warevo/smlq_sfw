cmake_minimum_required(VERSION 4.3)

set_property(DIRECTORY APPEND PROPERTY CMAKE_CONFIGURE_DEPENDS "${CMAKE_CURRENT_SOURCE_DIR}/VERSION")
file(READ "${CMAKE_CURRENT_SOURCE_DIR}/VERSION" PROJECT_VERSION)
string(STRIP "${PROJECT_VERSION}" PROJECT_VERSION)

project(smlq_sfw VERSION ${PROJECT_VERSION} LANGUAGES CXX)

set(CMAKE_CXX_STANDARD 23)
set(CMAKE_CXX_STANDARD_REQUIRED ON)
set(CMAKE_CXX_EXTENSIONS OFF)

list(APPEND CMAKE_MODULE_PATH "${CMAKE_CURRENT_SOURCE_DIR}/cmake")

include(CTest)
include(GNUInstallDirs)
include(aw_smlq_sfw__add_domain)

find_package(aw_tpl REQUIRED)
find_package(aw_tobus REQUIRED)
find_package(ZLIB REQUIRED)
find_package(Td CONFIG REQUIRED)
find_package(fmt REQUIRED)
find_package(spdlog REQUIRED)
find_package(nlohmann_json REQUIRED)
find_package(prometheus-cpp REQUIRED)
if(BUILD_TESTING)
    find_package(Catch2 REQUIRED)
    include(Catch)
endif()

add_subdirectory(lib/core)
add_subdirectory(lib/telemetry)
add_subdirectory(lib/net)
add_subdirectory(lib/channel_tg)
add_subdirectory(lib/storage)
add_subdirectory(lib/llm)
add_subdirectory(lib/brain)
add_subdirectory(app)
