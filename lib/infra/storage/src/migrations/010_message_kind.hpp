/** @file 010_message_kind.hpp task 130's step: how a stored message arrived, so its text keeps its provenance */

#ifndef STORAGE_MIGRATIONS_010_MESSAGE_KIND_HPP
#define STORAGE_MIGRATIONS_010_MESSAGE_KIND_HPP

#include "migrations/migration.hpp"

namespace aw::smlq_sfw::infra::storage::migrations {

/* The default is the typed message, which is every row written before this column existed and still the common case;
   a media message's row is the same row, with its transcript or description as the text and its kind beside it. The
   column carries no `CHECK` for the reason `direction` carries one and `mood_state`'s numbers do not: the spellings
   live in the store (`kind_text`), and a value this build does not know is refused by a read with
   `memory_schema_error` rather than stored as fact by a write. */
inline constexpr Migration kMessageKind{
    .name = "message_kind",
    .up = R"sql(
ALTER TABLE conversation_messages ADD COLUMN kind TEXT NOT NULL DEFAULT 'text';
)sql",
    .down = R"sql(
ALTER TABLE conversation_messages DROP COLUMN kind;
)sql",
};

} // namespace aw::smlq_sfw::infra::storage::migrations

#endif // STORAGE_MIGRATIONS_010_MESSAGE_KIND_HPP
