#ifndef CORE_TYPES_HPP
#define CORE_TYPES_HPP

#include <chrono>
#include <cstdint>
#include <string>

namespace aw::smlq_sfw::core {

using UserId = std::int64_t;
using ChatId = std::int64_t;
using MessageId = std::int64_t;
using TraceId = std::string; // exactly 16 lowercase hexadecimal characters

using Timestamp = std::chrono::sys_time<std::chrono::milliseconds>;

} // namespace aw::smlq_sfw::core

#endif // CORE_TYPES_HPP
