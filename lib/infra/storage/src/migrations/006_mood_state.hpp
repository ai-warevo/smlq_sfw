/** @file 006_mood_state.hpp Mood's step: one bounded emotional state per chat */

#ifndef STORAGE_MIGRATIONS_006_MOOD_STATE_HPP
#define STORAGE_MIGRATIONS_006_MOOD_STATE_HPP

#include "migrations/migration.hpp"

namespace aw::smlq_sfw::infra::storage::migrations {

/* One row per chat, the chat id being the key: one contact's conversation never moves the husband's mood. The three
   components are plain reals and carry no CHECK because the bounds are Brain's code, not the schema's: the engine
   clamps on every write and refuses an out-of-bounds row on read (`mood_state_invalid`), so a value this build did not
   write is named rather than silently stored as fact. `updated_at` is the engine's own clock in the store's fixed-width
   text form, because the next return-toward-baseline step is measured from it. */
inline constexpr Migration kMoodState{
    .name = "mood_state",
    .up = R"sql(
CREATE TABLE mood_state (
  chat_id INTEGER PRIMARY KEY,
  valence REAL NOT NULL,
  arousal REAL NOT NULL,
  energy REAL NOT NULL,
  updated_at TEXT NOT NULL
);
)sql",
    .down = R"sql(
DROP TABLE mood_state;
)sql",
};

} // namespace aw::smlq_sfw::infra::storage::migrations

#endif // STORAGE_MIGRATIONS_006_MOOD_STATE_HPP
