/** @file secret_string.hpp SecretString (a move-only owner that wipes its bytes when it dies) and wipe_string (the
    one place a std::string's buffer is cleared the same way) */

#ifndef PLATFORM_SECRET_STRING_HPP
#define PLATFORM_SECRET_STRING_HPP

#include "platform/wipe_memory.hpp"

#include <string>
#include <string_view>
#include <utility>

namespace aw::smlq_sfw::platform {

/** Wipes `value`'s buffer through `wipe_memory` and leaves it empty.
 *
 *  The whole allocation is wiped, to `capacity()` and not `size()`: a shorter value assigned over a longer one
 *  leaves the longer one's tail in the same buffer, still owned by the string. The short-string bodies of libc++,
 *  libstdc++ and the MSVC STL sit inside the object, right where `data()` points, so the same byte count covers
 *  that layout too — this is the one place that decides capacity over size. */
void wipe_string(std::string& value) noexcept;

/** Owns one secret and wipes it when the container dies.
 *
 *  It is move-only, so a secret has one owner and no copy is silently made; every move wipes whatever it leaves
 *  behind, including the bytes a short value left in the source's own object (the move copied them out of
 *  short-string storage rather than transferring a buffer). The value is read with `view()` only at the handover,
 *  and the type has no `fmt::formatter` and no conversion operator, so `fmt::format("{}", secret)` and a log call
 *  are compile errors rather than a rule a reviewer has to catch. */
class SecretString {
public:
    /* Empty: nothing to wipe. */
    SecretString() noexcept = default;

    /* Takes `value` and wipes what the move left behind in it. */
    explicit SecretString(std::string&& value) noexcept
        : value_(std::move(value)) {
        wipe_string(value);
    }

    /* Copies `value`, for a literal or a test where the source is not a buffer this type owns. */
    explicit SecretString(std::string_view value)
        : value_(value) {}

    ~SecretString() noexcept { wipe_string(value_); }

    SecretString(const SecretString&) = delete;
    SecretString& operator=(const SecretString&) = delete;

    SecretString(SecretString&& other) noexcept
        : value_(std::move(other.value_)) {
        wipe_string(other.value_);
    }

    SecretString& operator=(SecretString&& other) noexcept {
        /* Self-move would wipe the value, then move the wiped string onto itself. */
        if (this != &other) {
            wipe_string(value_);
            value_ = std::move(other.value_);
            wipe_string(other.value_);
        }
        return *this;
    }

    /* The value, for a handover to a callee that copies it (TDLib's request); the callee's copy is its own. */
    [[nodiscard]] std::string_view view() const noexcept { return value_; }

    [[nodiscard]] bool empty() const noexcept { return value_.empty(); }

private:
    std::string value_;
};

} // namespace aw::smlq_sfw::platform

#endif // PLATFORM_SECRET_STRING_HPP
