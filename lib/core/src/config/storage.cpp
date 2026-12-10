/** @file storage.cpp The storage section: its field map, key table, integral range and the rules validate_config()
    reports for the database path and retention. */

#include "core/config/storage.hpp"

#include "config/json_support.hpp"
#include "config/sections.hpp"

#include <fmt/core.h>
#include <nlohmann/json.hpp>

#include <array>
#include <cstddef>
#include <limits>
#include <string>
#include <string_view>
#include <utility>

namespace aw::smlq_sfw::core {

NLOHMANN_DEFINE_TYPE_NON_INTRUSIVE_WITH_DEFAULT(StorageConfig, path, retention_days, trace_retention_days)

namespace {

constexpr auto kStorageKeys = std::to_array<std::string_view>({"path", "retention_days", "trace_retention_days"});

constexpr auto kStorageIntegers = std::to_array<config_detail::IntegralField>({
    {"/retention_days", std::numeric_limits<int>::min(), std::numeric_limits<int>::max()},
    {"/trace_retention_days", std::numeric_limits<int>::min(), std::numeric_limits<int>::max()},
});

} // namespace

namespace config_detail {

std::expected<StorageConfig, std::string> parse_storage(const nlohmann::json& doc) {
    const auto section = doc.find("storage");
    if (section == doc.end()) return StorageConfig{};
    if (section->is_object()) {
        if (auto unknown = first_unknown_key(*section, "storage.", kStorageKeys); !unknown.empty()) {
            return std::unexpected(fmt::format("unknown key '{}'", unknown));
        }
        if (auto bad = first_bad_integer(*section, "storage.", kStorageIntegers); !bad.empty()) {
            return std::unexpected(std::move(bad));
        }
    }
    return decode<StorageConfig>(*section);
}

std::string validate_storage(const StorageConfig& cfg) {
    /* The store cannot open an unnamed file, and a path is not a secret, so naming it is safe. */
    if (cfg.path.empty()) return "storage.path must be non-empty";
    if (cfg.retention_days <= 0) return "storage.retention_days must be > 0";
    if (cfg.trace_retention_days <= 0) return "storage.trace_retention_days must be > 0";
    return {};
}

} // namespace config_detail

} // namespace aw::smlq_sfw::core
