/** @file storage_time.hpp format_timestamp / parse_timestamp — the one text form of a stored message date */

#ifndef STORAGE_TIME_HPP
#define STORAGE_TIME_HPP

#include "core/types.hpp"

#include <optional>
#include <string>
#include <string_view>

namespace aw::smlq_sfw::infra::storage {

/* `YYYY-MM-DDTHH:MM:SSZ`, whole seconds, UTC. The schema stores `created_at` as TEXT and orders by it, so the
   least-dated message sorts first as long as every value has this fixed width. */
[[nodiscard]] std::string format_timestamp(core::Timestamp value);

/* The inverse, for a row read back. Empty for text this store did not write. */
[[nodiscard]] std::optional<core::Timestamp> parse_timestamp(std::string_view text);

} // namespace aw::smlq_sfw::infra::storage

#endif // STORAGE_TIME_HPP
