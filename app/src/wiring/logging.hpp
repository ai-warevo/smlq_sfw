/** @file logging.hpp configure_logging — the level, the version line and the resolved-config record, private to
    app/src/wiring/ */

#ifndef APP_SRC_WIRING_LOGGING_HPP
#define APP_SRC_WIRING_LOGGING_HPP

#include "core/config.hpp"

namespace aw::smlq_sfw::app::wiring {

/* Applies the configured level and logs the version and the resolved configuration (never a secret: a proxy is
   named only as set/unset, and the addresses are printed through their checked str()). Returns kExitConfig when the
   level is not a level — a config that bypassed validate_config(), a programming error — and kExitOk otherwise. */
[[nodiscard]] int configure_logging(const core::Config& config);

} // namespace aw::smlq_sfw::app::wiring

#endif // APP_SRC_WIRING_LOGGING_HPP
