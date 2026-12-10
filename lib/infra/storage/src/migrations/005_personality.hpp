/** @file 005_personality.hpp Personality's step: the append-only profile versions and the examples approved with them */

#ifndef STORAGE_MIGRATIONS_005_PERSONALITY_HPP
#define STORAGE_MIGRATIONS_005_PERSONALITY_HPP

#include "migrations/migration.hpp"

namespace aw::smlq_sfw::infra::storage::migrations {

/* `version` is the primary key and the audit trail: an approval appends the next number and never rewrites an earlier
   row, so a reply always reads one whole approved profile. An example belongs to the version it was approved with,
   and the foreign key is why a version can never be read with half its examples. Neither table has an index: the
   table is a handful of rows and the read is `ORDER BY version DESC LIMIT 1`. */
inline constexpr Migration kPersonality{
    .name = "personality",
    .up = R"sql(
CREATE TABLE personality_profile (
  version INTEGER PRIMARY KEY,
  system_prompt TEXT NOT NULL,
  approved_at TEXT NOT NULL
);
CREATE TABLE personality_example (
  id INTEGER PRIMARY KEY,
  version INTEGER NOT NULL REFERENCES personality_profile(version),
  text TEXT NOT NULL
);
)sql",
    .down = R"sql(
DROP TABLE personality_example;
DROP TABLE personality_profile;
)sql",
};

} // namespace aw::smlq_sfw::infra::storage::migrations

#endif // STORAGE_MIGRATIONS_005_PERSONALITY_HPP
