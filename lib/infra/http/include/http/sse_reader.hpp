/** @file sse_reader.hpp SseReader: the events of a text/event-stream body out of the bytes as they arrive — a line
    cut anywhere waits for the rest, a comment is no event, and the bytes fed are bounded */

#ifndef INFRA_HTTP_SSE_READER_HPP
#define INFRA_HTTP_SSE_READER_HPP

/* The event-stream format and nothing of what any server's events mean
   (https://html.spec.whatwg.org/multipage/server-sent-events.html#parsing-an-event-stream): `data: text` lines, a
   line that starts with a colon as a comment, a blank line that dispatches the event, and `event`/`id`/`retry`
   fields a reader of payloads never needs. One reader per response; what a payload is — a chat delta, a sentinel —
   is the client's. */

#include <cstddef>
#include <optional>
#include <string>
#include <string_view>

namespace aw::smlq_sfw::infra::http {

class SseReader {
public:
    /* The bytes of one read, in order. A line may end anywhere and a UTF-8 sequence may be split across two reads:
       nothing is cut before the line's own end. False when the bytes would take the body past `limit`, and then
       nothing was taken. */
    bool feed(std::string_view bytes, std::size_t limit);

    /* The next complete event's data — its `data:` lines joined with "\n" — or nullopt while the bytes so far end
       before one. A comment, an unknown field and a blank line with no data above it are no event. */
    [[nodiscard]] std::optional<std::string> next();

private:
    std::string pending_; /* the bytes from `unread_` on: whole lines not yet read, then the one being assembled */
    std::size_t unread_ = 0;
    std::string data_; /* the data lines of the event being assembled */
    std::size_t fed_ = 0;
    bool has_data_ = false;
};

} // namespace aw::smlq_sfw::infra::http

#endif // INFRA_HTTP_SSE_READER_HPP
