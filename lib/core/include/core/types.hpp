/** @file types.hpp UserId, ChatId, MessageId, TraceId — aliases of int64_t / string, named for the reader */

#ifndef CORE_TYPES_HPP
#define CORE_TYPES_HPP

#include <chrono>
#include <cstdint>
#include <string>

namespace aw::smlq_sfw::core {

using UserId = std::int64_t;
using ChatId = std::int64_t;
using MessageId = std::int64_t;
/* Exactly 16 lowercase hexadecimal characters. The alias cannot enforce that, so every trace id is produced by a
   source in core/trace_id.hpp, which is where the format is checked. */
using TraceId = std::string;

using Timestamp = std::chrono::sys_time<std::chrono::milliseconds>;

/* The severity ladder the logger filters on. It lives here, in the shared vocabulary, because config validates it
   and telemetry filters on it, and telemetry links core: telemetry::LogLevel is an alias of this type. */
enum class LogLevel : std::uint8_t { Trace, Debug, Info, Warn, Error, Critical };

} // namespace aw::smlq_sfw::core

#endif // CORE_TYPES_HPP
