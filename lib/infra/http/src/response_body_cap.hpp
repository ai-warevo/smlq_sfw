/** @file response_body_cap.hpp The ceiling on a response body: the write callback's decision, split out pure so
    the boundary is pinned without a socket. */

#ifndef INFRA_HTTP_RESPONSE_BODY_CAP_HPP
#define INFRA_HTTP_RESPONSE_BODY_CAP_HPP

/* Private to the transport. libcurl appends whatever the server sends to one std::string, after inflating it:
   a compressed body of a few kilobytes can expand without limit, and the eventual bad_alloc would be raised inside
   libcurl's C write callback, where an exception is undefined behaviour. A ceiling here turns the expansion into
   the ordinary CURLE_WRITE_ERROR the transport already reports as http_unavailable. */

#include <cstddef>
#include <string>

namespace aw::smlq_sfw::infra::http {

/* A completion or a transcript is a few kilobytes; one MiB leaves room for a verbose envelope and still bounds the
   allocation. */
inline constexpr std::size_t kMaxResponseBodyBytes = 1U << 20U;

/* Appends `count` bytes only when they fit under `limit` and returns how many are now accounted for, so the 0 of a
   refusal is the short write libcurl turns into CURLE_WRITE_ERROR. A chunk that would cross the limit is refused
   whole: half a JSON envelope is no use to the validator, and truncating it would cost the same refusal. */
[[nodiscard]] inline std::size_t append_capped(std::string& body, const char* data, std::size_t count,
                                               std::size_t limit) {
    if (count > limit || body.size() > limit - count) return 0;
    body.append(data, count);
    return count;
}

} // namespace aw::smlq_sfw::infra::http

#endif // INFRA_HTTP_RESPONSE_BODY_CAP_HPP
