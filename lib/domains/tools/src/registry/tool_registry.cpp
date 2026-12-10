/** @file tool_registry.cpp ToolRegistry: one provider's specs at a time, and the catalog they make */

#include "registry/tool_registry.hpp"

#include "telemetry/logger.hpp"

namespace tel = aw::smlq_sfw::telemetry;

namespace aw::smlq_sfw::tools {

void ToolRegistry::add(std::size_t slot, const std::vector<core::ToolSpec>& specs) {
    ++version_;
    for (const auto& spec : specs) {
        const auto [entry, added] = owners_.emplace(spec.name, slot);
        if (!added) {
            tel::Warn("tools: '{}' is claimed twice — the first slot {} keeps it, slot {} is ignored", spec.name,
                      entry->second, slot);
            continue;
        }
        specs_.push_back(spec);
    }
}

std::optional<std::size_t> ToolRegistry::owner_of(const std::string& name) const {
    const auto entry = owners_.find(name);
    if (entry == owners_.end()) return std::nullopt;
    return entry->second;
}

core::ToolCatalog ToolRegistry::catalog() const {
    return core::ToolCatalog{version_, specs_};
}

} // namespace aw::smlq_sfw::tools
