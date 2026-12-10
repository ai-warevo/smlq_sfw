/** @file tool_registry.cpp ToolRegistry: one provider's tools at a time, and the catalog they make */

#include "registry/tool_registry.hpp"

#include "telemetry/logger.hpp"

namespace tel = aw::smlq_sfw::telemetry;

namespace aw::smlq_sfw::tools {

void ToolRegistry::add(std::size_t slot, const std::vector<CatalogEntry>& entries) {
    ++version_;
    for (const auto& entry : entries) {
        const auto [record, added] = owners_.emplace(entry.spec.name, Owner{slot, entry.label});
        if (!added) {
            tel::Warn("tools: '{}' is claimed twice — the first slot {} keeps it, slot {} is ignored", entry.spec.name,
                      record->second.slot, slot);
            continue;
        }
        specs_.push_back(entry.spec);
    }
}

std::optional<std::size_t> ToolRegistry::owner_of(const std::string& name) const {
    const auto record = owners_.find(name);
    if (record == owners_.end()) return std::nullopt;
    return record->second.slot;
}

core::ToolName ToolRegistry::label_of(const std::string& name) const {
    const auto record = owners_.find(name);
    return record == owners_.end() ? core::ToolName::unknown : record->second.label;
}

core::ToolCatalog ToolRegistry::catalog() const {
    return core::ToolCatalog{version_, specs_};
}

} // namespace aw::smlq_sfw::tools
