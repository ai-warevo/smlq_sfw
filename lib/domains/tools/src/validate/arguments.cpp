/** @file arguments.cpp parse_arguments: the model's arguments as a JSON object, or the one reason they are not one */

#include "validate/arguments.hpp"

#include <string>
#include <utility>

namespace aw::smlq_sfw::tools {

std::expected<nlohmann::json, core::Error> parse_arguments(core::TraceId trace_id, std::string_view arguments_json) {
    auto arguments = nlohmann::json::parse(arguments_json, nullptr, /*allow_exceptions=*/false);
    if (arguments.is_discarded() || !arguments.is_object()) {
        return std::unexpected(core::Error{core::ErrorCode::tool_arguments_invalid,
                                           "the arguments are not a JSON object", std::move(trace_id)});
    }
    return arguments;
}

} // namespace aw::smlq_sfw::tools
