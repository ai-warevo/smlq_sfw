aw_smlq_sfw__add_domain(core
    SOURCES
        src/config/address.cpp
        src/config/config.cpp
        src/config/json_support.cpp
        src/config/llm.cpp
        src/config/logging.cpp
        src/config/storage.cpp
        src/config/telegram.cpp
        src/error.cpp
    TEST_SOURCES
        tests/config_llm_test.cpp
        tests/config_test.cpp
        tests/config_validation_test.cpp
        tests/core_test.cpp
        tests/test_trace_id.cpp
    DEPS
        aw::aw_tpl
        nlohmann_json::nlohmann_json
        fmt::fmt
        ctre::ctre
)

if(BUILD_TESTING)
    # The example file is the user-facing template; the tests read the real one so it cannot drift from validate_config().
    get_filename_component(SMLQ_SFW_ROOT "${CMAKE_CURRENT_SOURCE_DIR}/../.." ABSOLUTE)
    target_compile_definitions(core_tests PRIVATE SMLQ_SFW_CONFIG_EXAMPLE="${SMLQ_SFW_ROOT}/config.json.example")
endif()
