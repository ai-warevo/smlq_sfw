#ifndef CORE_EVENTS_ENVELOPE_HPP
#define CORE_EVENTS_ENVELOPE_HPP

#include "core/types.hpp"

#include <concepts>
#include <cstddef>
#include <type_traits>

namespace aw::smlq_sfw::core::events {

/* The first member of every bus message: the id that ties a reply, a log line and a metric to the message that
   caused them. Every event and command struct in this tree starts with `Envelope`-shaped members (trace_id
   first); `has_trace_first<T>` below is the compile-time check that it does. */
struct Envelope {
    TraceId trace_id;
};

template <class T>
concept HasTraceFirst = requires(const T& t) {
    { t.trace_id } -> std::same_as<const TraceId&>;
} && std::is_standard_layout_v<T> && offsetof(T, trace_id) == 0;

} // namespace aw::smlq_sfw::core::events

#endif // CORE_EVENTS_ENVELOPE_HPP
