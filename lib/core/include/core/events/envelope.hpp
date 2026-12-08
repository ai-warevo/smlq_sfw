/** @file envelope.hpp Envelope + HasTraceFirst<T>: every message starts with trace_id */

#ifndef CORE_EVENTS_ENVELOPE_HPP
#define CORE_EVENTS_ENVELOPE_HPP

#include "core/types.hpp"

#include <concepts>
#include <cstddef>
#include <type_traits>

namespace aw::smlq_sfw::core::events {

/* The first member of every bus message: the id that ties a reply, a log line and a metric to the message that
   caused them. Every event and command struct in this tree starts with `Envelope`-shaped members (trace_id
   first); `HasTraceFirst<T>` below is the compile-time check that it does. */
struct Envelope {
    TraceId trace_id;
};

/* `offsetof` is defined only for a standard-layout class. That excludes every real message on MSVC Debug: its
   STL gives std::string (TraceId) a base class with debug bookkeeping, and a member with a base class makes the
   enclosing struct non-standard-layout. So the member is checked everywhere, and its position only where the
   language lets us — on MSVC Debug a misplaced trace_id compiles, and the clang and gcc gates catch it. */
template <class T>
[[nodiscard]] constexpr bool trace_id_first_or_unchecked() {
    if constexpr (std::is_standard_layout_v<T>) return offsetof(T, trace_id) == 0;
    return true;
}

template <class T>
concept HasTraceFirst = requires(const T& t) {
    { t.trace_id } -> std::same_as<const TraceId&>;
} && trace_id_first_or_unchecked<T>();

} // namespace aw::smlq_sfw::core::events

#endif // CORE_EVENTS_ENVELOPE_HPP
