/** @file traces.hpp print_traces / print_trace — the journal inspection commands behind --traces and --trace */

#ifndef APP_TRACES_HPP
#define APP_TRACES_HPP

#include "core/config.hpp"
#include "core/types.hpp"

#include <cstddef>

namespace aw::smlq_sfw::app {

/* Prints the newest `limit` turns, each aggregated by trace id and followed by its steps, and returns the process exit
   code: `kExitOk` on a print, `kExitFatal` when the database is absent or cannot be read. Metadata only — the journal
   has no field for a message, a prompt, a tool argument or a reply, so nothing here can print one. */
[[nodiscard]] int print_traces(const core::Config& config, std::size_t limit);

/* Prints one turn's steps, or a "no steps" line for a well-formed id the journal does not know. Same exit codes. */
[[nodiscard]] int print_trace(const core::Config& config, const core::TraceId& trace_id);

} // namespace aw::smlq_sfw::app

#endif // APP_TRACES_HPP
