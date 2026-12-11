/** @file stream_deadline.hpp Which of a stream's two deadlines has passed, split out pure so the transport's
    decision is pinned without a socket */

#ifndef INFRA_HTTP_STREAM_DEADLINE_HPP
#define INFRA_HTTP_STREAM_DEADLINE_HPP

/* Private to the transport. The first-chunk and idle deadlines have no libcurl option: the transport measures them
   on its clock from inside libcurl's progress callback and aborts the transfer when one has passed. */

#include <chrono>
#include <cstdint>

namespace aw::smlq_sfw::infra::http {

enum class StreamDeadline : std::uint8_t { none, first_chunk, idle };

/* The first piece has a bound of its own because the server has a whole prompt to read before it writes one, and
   every piece after it only has to follow the last. A deadline of zero is no deadline; `since_start` and
   `since_last_chunk` are what the transport's clock said when it asked. */
[[nodiscard]] constexpr StreamDeadline stream_deadline(std::chrono::milliseconds since_start,
                                                       std::chrono::milliseconds since_last_chunk, bool got_first_chunk,
                                                       std::chrono::milliseconds first_chunk_timeout,
                                                       std::chrono::milliseconds idle_timeout) noexcept {
    const auto zero = std::chrono::milliseconds::zero();
    if (!got_first_chunk)
        return first_chunk_timeout > zero && since_start >= first_chunk_timeout ? StreamDeadline::first_chunk
                                                                                : StreamDeadline::none;
    return idle_timeout > zero && since_last_chunk >= idle_timeout ? StreamDeadline::idle : StreamDeadline::none;
}

} // namespace aw::smlq_sfw::infra::http

#endif // INFRA_HTTP_STREAM_DEADLINE_HPP
