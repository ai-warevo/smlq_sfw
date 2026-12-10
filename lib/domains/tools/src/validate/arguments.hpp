/** @file arguments.hpp parse_arguments — the one gate between the model's text and a provider's fields */

#ifndef TOOLS_SRC_VALIDATE_ARGUMENTS_HPP
#define TOOLS_SRC_VALIDATE_ARGUMENTS_HPP

/* The executor's argument gate, shared by every tool: the model writes JSON, and a call whose arguments are not a
   JSON object is answered with `tool_arguments_invalid` before any provider sees it. What a field must be — its type,
   its range, which keys may appear — stays the tool's own check, because only the tool knows its schema. */

#include "core/error.hpp"
#include "core/tools/tool.hpp"

#include <expected>
#include <string_view>

#include <nlohmann/json.hpp>

namespace aw::smlq_sfw::tools {

/* The arguments as an object, or the refusal the model reads. The failure is not logged here: the executor logs one
   line per call with the trace, the tool and the code, and a second line for the same refusal would only make the
   counter it belongs to harder to read. */
[[nodiscard]] std::expected<nlohmann::json, core::Error> parse_arguments(core::TraceId trace_id,
                                                                         std::string_view arguments_json);

} // namespace aw::smlq_sfw::tools

#endif // TOOLS_SRC_VALIDATE_ARGUMENTS_HPP
