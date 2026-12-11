aw_smlq_sfw__add_domain(llm
    SOURCES
        src/description_cache.cpp
        src/llama_client.cpp
        src/llama_describer.cpp
        src/llama_embedding.cpp
        src/llama_request.cpp
        src/response_validator.cpp
    TEST_SOURCES
        tests/description_cache_test.cpp
        tests/describer_test.cpp
        tests/embedding_test.cpp
        tests/facts_schema_test.cpp
        tests/llm_test.cpp
        tests/validator_test.cpp
    DEPS
        smlq_sfw::core
        smlq_sfw::http
        smlq_sfw::sha256
        nlohmann_json::nlohmann_json
        fmt::fmt
        aw::aw_tpl
    PRIVATE_DEPS
        smlq_sfw::telemetry
        CURL::libcurl
)

# The server's answer is untrusted: a malformed envelope must be an Error, never an exception or a bad read. The
# target exists only under SMLQ_FUZZ (the clang-22-libstdcxx-fuzz preset); see docs/FUZZING.md.
aw_smlq_sfw__add_fuzz_target(llm completion
    SOURCE tests/fuzz/completion_fuzz.cpp
    CORPUS tests/fuzz/corpus/completion
    DEPS smlq_sfw::telemetry
)
