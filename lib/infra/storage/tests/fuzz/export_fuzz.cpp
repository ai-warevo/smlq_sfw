/** @file export_fuzz.cpp libFuzzer over the Telegram export parser: a file from outside the process, read whole */

#include "history_export_parser.hpp"

#include "core/trace_id.hpp"
#include "telemetry/logger.hpp"

#include <cstddef>
#include <cstdint>
#include <string_view>

namespace core = aw::smlq_sfw::core;
namespace storage = aw::smlq_sfw::infra::storage;
namespace telemetry = aw::smlq_sfw::telemetry;

/* The parser logs a Warn for a missing owner and an Error for a refused document; keep the fuzz output readable. */
extern "C" int LLVMFuzzerInitialize(int*, char***) {
    telemetry::Logger::SetLevel(core::LogLevel::Critical);
    return 0;
}

extern "C" int LLVMFuzzerTestOneInput(const std::uint8_t* data, std::size_t size) {
    const std::string_view text{reinterpret_cast<const char*>(data), size};
    (void)storage::parse_export(text, core::SequentialTraceIdSource::for_index(1));
    return 0;
}
