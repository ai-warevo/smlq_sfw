aw_smlq_sfw__add_domain(core
    SOURCES
        src/config/address.cpp
        src/config/brain.cpp
        src/config/config.cpp
        src/config/facts.cpp
        src/config/json_support.cpp
        src/config/llm.cpp
        src/config/logging.cpp
        src/config/storage.cpp
        src/config/telegram.cpp
        src/error.cpp
    TEST_SOURCES
        tests/config_extends_test.cpp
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
    # The tracked config templates (app/config.base.json and the per-mode .example files) are the user-facing contract; the
    # tests read the real files so they cannot drift from validate_config() or from each other.
    get_filename_component(SMLQ_SFW_ROOT "${CMAKE_CURRENT_SOURCE_DIR}/../.." ABSOLUTE)
    target_compile_definitions(core_tests PRIVATE SMLQ_SFW_ROOT="${SMLQ_SFW_ROOT}")
endif()
