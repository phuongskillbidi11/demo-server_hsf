#pragma once

#include <sqlite3.h>
#include <stdexcept>
#include <string>

// Thin RAII wrapper around a prepared sqlite3_stmt.
class Statement {
public:
    Statement(sqlite3* db, const std::string& sql) {
        if (sqlite3_prepare_v2(db, sql.c_str(), -1, &stmt_, nullptr) != SQLITE_OK) {
            throw std::runtime_error(std::string("SQL prepare failed: ") + sqlite3_errmsg(db));
        }
    }

    ~Statement() {
        if (stmt_) sqlite3_finalize(stmt_);
    }

    Statement(const Statement&) = delete;
    Statement& operator=(const Statement&) = delete;

    void bind(int index, const std::string& value) {
        sqlite3_bind_text(stmt_, index, value.c_str(), -1, SQLITE_TRANSIENT);
    }

    void bind(int index, long long value) {
        sqlite3_bind_int64(stmt_, index, value);
    }

    void bind(int index, int value) {
        sqlite3_bind_int(stmt_, index, value);
    }

    void bindNull(int index) {
        sqlite3_bind_null(stmt_, index);
    }

    // Advances to the next row. Returns true if a row is available.
    bool step() {
        int rc = sqlite3_step(stmt_);
        if (rc == SQLITE_ROW) return true;
        if (rc == SQLITE_DONE) return false;
        throw std::runtime_error(std::string("SQL step failed: ") + sqlite3_errmsg(sqlite3_db_handle(stmt_)));
    }

    void reset() {
        sqlite3_reset(stmt_);
        sqlite3_clear_bindings(stmt_);
    }

    bool isNull(int col) const {
        return sqlite3_column_type(stmt_, col) == SQLITE_NULL;
    }

    std::string getText(int col) const {
        const unsigned char* text = sqlite3_column_text(stmt_, col);
        return text ? reinterpret_cast<const char*>(text) : "";
    }

    long long getInt64(int col) const {
        return sqlite3_column_int64(stmt_, col);
    }

    int getInt(int col) const {
        return sqlite3_column_int(stmt_, col);
    }

    sqlite3_stmt* raw() const { return stmt_; }

private:
    sqlite3_stmt* stmt_ = nullptr;
};
