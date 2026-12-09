/** @file migration.hpp One migration: the statements that build a schema version and the ones that undo it */

#ifndef STORAGE_MIGRATIONS_MIGRATION_HPP
#define STORAGE_MIGRATIONS_MIGRATION_HPP

#include <string_view>

namespace aw::smlq_sfw::infra::storage::migrations {

/* One step of the schema. A migration is one file in this directory named `<version>_<what it creates>`, defining one
   `inline constexpr Migration`; `migrator.cpp` lists the files in version order, which is the order they run and the
   version `PRAGMA user_version` counts.

   `up` creates what the phase stores; `down` is its exact inverse, so a rollback leaves the file with the schema of the
   previous version. Both are statement lists, and the migrator runs each inside the step's own transaction. */
struct Migration {
    std::string_view name;
    std::string_view up;
    std::string_view down;
};

} // namespace aw::smlq_sfw::infra::storage::migrations

#endif // STORAGE_MIGRATIONS_MIGRATION_HPP
