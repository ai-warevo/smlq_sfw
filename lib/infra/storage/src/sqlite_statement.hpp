/** @file sqlite_statement.hpp Statement and the bind/column helpers every statement in this module is built from */

#ifndef STORAGE_SQLITE_STATEMENT_HPP
#define STORAGE_SQLITE_STATEMENT_HPP

#include "core/types.hpp"

#include <sqlite3.h>

#include <cstdint>
#include <optional>
#include <string>
#include <string_view>
#include <vector>

namespace aw::smlq_sfw::infra::storage {

/* A prepared statement, finalised by its destructor. `rc()` is prepare's result; a caller checks it before binding,
   because SQLite reports an unparsable statement there and not in the statement. */
class Statement {
public:
    Statement(sqlite3* db, const char* sql)
        : rc_(sqlite3_prepare_v2(db, sql, -1, &stmt_, nullptr)) {}
    ~Statement() {
        if (stmt_ != nullptr) sqlite3_finalize(stmt_);
    }
    Statement(const Statement&) = delete;
    Statement& operator=(const Statement&) = delete;
    Statement(Statement&&) = delete;
    Statement& operator=(Statement&&) = delete;

    [[nodiscard]] int rc() const { return rc_; }
    [[nodiscard]] sqlite3_stmt* get() const { return stmt_; }

private:
    sqlite3_stmt* stmt_ = nullptr;
    int rc_ = SQLITE_ERROR;
};

inline int bind_i64(sqlite3_stmt* stmt, int index, std::int64_t value) {
    return sqlite3_bind_int64(stmt, index, value);
}

/* SQLITE_TRANSIENT: SQLite copies the bytes, so a temporary string is safe to bind. */
inline int bind_text(sqlite3_stmt* stmt, int index, std::string_view value) {
    return sqlite3_bind_text(stmt, index, value.data(), static_cast<int>(value.size()), SQLITE_TRANSIENT);
}

/* SQLITE_TRANSIENT for the same reason: the encoded vector is a temporary the statement must copy. */
inline int bind_blob(sqlite3_stmt* stmt, int index, const std::vector<std::uint8_t>& bytes) {
    return sqlite3_bind_blob(stmt, index, bytes.data(), static_cast<int>(bytes.size()), SQLITE_TRANSIENT);
}

/* A fact whose message was not kept binds SQL NULL, which is what its column is for. */
inline int bind_optional_i64(sqlite3_stmt* stmt, int index, const std::optional<core::MessageId>& value) {
    return value ? sqlite3_bind_int64(stmt, index, *value) : sqlite3_bind_null(stmt, index);
}

inline std::string column_text(sqlite3_stmt* stmt, int index) {
    const auto* text = sqlite3_column_text(stmt, index);
    if (text == nullptr) return {};
    // NOLINTNEXTLINE(cppcoreguidelines-pro-type-reinterpret-cast) — SQLite hands back the UTF-8 bytes as unsigned char
    return std::string{reinterpret_cast<const char*>(text),
                       static_cast<std::size_t>(sqlite3_column_bytes(stmt, index))};
}

} // namespace aw::smlq_sfw::infra::storage

#endif // STORAGE_SQLITE_STATEMENT_HPP
