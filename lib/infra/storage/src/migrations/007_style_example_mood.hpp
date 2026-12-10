/** @file 007_style_example_mood.hpp task 127's step: the mood a style example was approved for */

#ifndef STORAGE_MIGRATIONS_007_STYLE_EXAMPLE_MOOD_HPP
#define STORAGE_MIGRATIONS_007_STYLE_EXAMPLE_MOOD_HPP

#include "migrations/migration.hpp"

namespace aw::smlq_sfw::infra::storage::migrations {

/* A tag, not a foreign key: the three labels are Brain's enum (`core::MoodLabel`) and not a table, and the lookup is a
   sort over at most thirty rows. The column carries no `CHECK`, for the reason `mood_state` carries none either — the
   labels' spelling lives in `core::mood_label_name`, and an unknown tag is used last by the engine rather than refused
   by a read. The empty default is the untagged example: what every profile approved before this column existed reads
   as, and what an approval may still write. */
inline constexpr Migration kStyleExampleMood{
    .name = "style_example_mood",
    .up = R"sql(
ALTER TABLE personality_example ADD COLUMN mood TEXT NOT NULL DEFAULT '';
)sql",
    .down = R"sql(
ALTER TABLE personality_example DROP COLUMN mood;
)sql",
};

} // namespace aw::smlq_sfw::infra::storage::migrations

#endif // STORAGE_MIGRATIONS_007_STYLE_EXAMPLE_MOOD_HPP
