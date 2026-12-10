/** @file tool_registry.hpp ToolRegistry — the name index and the catalog of the tools one executor serves */

#ifndef TOOLS_SRC_REGISTRY_TOOL_REGISTRY_HPP
#define TOOLS_SRC_REGISTRY_TOOL_REGISTRY_HPP

/* The catalog's own index, one entry per tool name, each naming the provider slot that serves it. Registration is what
   builds it — providers contribute their specs when the executor is built — and nothing registers once the run uses
   the executor, so a lookup from the pool's threads needs no lock. */

#include "core/tools/tool.hpp"

#include <cstddef>
#include <cstdint>
#include <optional>
#include <string>
#include <unordered_map>
#include <vector>

namespace aw::smlq_sfw::tools {

class ToolRegistry {
public:
    /* Adds one provider's specs under `slot`. A name registered twice keeps its first owner and is logged: two
       providers claiming one name is a wiring defect, not a configuration one, and dispatching by "whichever was
       registered last" would make it a silent one. */
    void add(std::size_t slot, const std::vector<core::ToolSpec>& specs);

    /* The provider slot serving `name`, if any. A `std::string` rather than a view, so a lookup on every call does
       not allocate to compare: the call's name is the string it searches for. */
    [[nodiscard]] std::optional<std::size_t> owner_of(const std::string& name) const;

    /* The catalog the model is shown: every spec in registration order, and the version it was read at. The version
       counts the registrations rather than the tools, because it is a cache's key for "the set can have changed" — two
       providers contributing five tools each read as two, not ten — so 0 is the empty catalog. */
    [[nodiscard]] core::ToolCatalog catalog() const;

private:
    std::int32_t version_{0};
    std::vector<core::ToolSpec> specs_;
    std::unordered_map<std::string, std::size_t> owners_;
};

} // namespace aw::smlq_sfw::tools

#endif // TOOLS_SRC_REGISTRY_TOOL_REGISTRY_HPP
