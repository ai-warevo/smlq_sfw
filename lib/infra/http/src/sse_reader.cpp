/** @file sse_reader.cpp SseReader: lines end at LF (a CR before it is CRLF), an event is its data lines,
    dispatched at the blank line */

#include "http/sse_reader.hpp"

#include <utility>

namespace aw::smlq_sfw::infra::http {

bool SseReader::feed(std::string_view bytes, std::size_t limit) {
    if (bytes.size() > limit || fed_ > limit - bytes.size()) return false;
    fed_ += bytes.size();
    pending_.append(bytes);
    return true;
}

std::optional<std::string> SseReader::next() {
    while (true) {
        const auto end = pending_.find('\n', unread_);
        if (end == std::string::npos) {
            /* The lines read are dropped at once, so the view below never outlives the bytes it looks at. */
            pending_.erase(0, unread_);
            unread_ = 0;
            return std::nullopt;
        }
        std::string_view line{pending_.data() + unread_, end - unread_};
        unread_ = end + 1;
        /* A CR is only a line's second-to-last byte: a lone CR is no line end here, and a CR that ends a read is
           still waiting for the LF that may follow it. */
        if (!line.empty() && line.back() == '\r') line.remove_suffix(1);
        if (line.empty()) {
            /* The event is over: dispatched when it carried data, and a keep-alive otherwise. */
            if (!has_data_) continue;
            has_data_ = false;
            return std::exchange(data_, {});
        }
        const auto colon = line.find(':');
        const auto name = colon == std::string_view::npos ? line : line.substr(0, colon);
        /* A comment is the empty field name; `event`, `id` and `retry` are fields nobody reads here. */
        if (name != "data") continue;
        auto value = colon == std::string_view::npos ? std::string_view{} : line.substr(colon + 1);
        /* One space after the colon is the format's, not the data's. */
        if (!value.empty() && value.front() == ' ') value.remove_prefix(1);
        if (has_data_) data_.push_back('\n');
        has_data_ = true;
        data_.append(value);
    }
}

} // namespace aw::smlq_sfw::infra::http
