#pragma once

#include <memory>
#include <mutex>
#include <sqlite3.h>
#include <string>

#include "Statement.h"

// Owns the single SQLite connection for the demo server and applies the
// schema on startup. All access is serialized behind a mutex since
// cpp-httplib handles requests on a thread pool but SQLite's default
// (non-serialized) build is not safe for concurrent use of one connection.
class Database {
public:
    explicit Database(const std::string& path);
    ~Database();

    Database(const Database&) = delete;
    Database& operator=(const Database&) = delete;

    void initSchema();

    // Runs a statement that returns no rows (INSERT/UPDATE/DELETE/DDL).
    void exec(const std::string& sql);

    // True when the table already carries the column.
    //
    // initSchema() creates tables with CREATE TABLE IF NOT EXISTS, which does
    // nothing at all once the table exists -- adding a column to that statement
    // changes new databases only and leaves every existing one behind, silently.
    // Adding a column therefore needs an explicit ALTER, and the ALTER needs
    // this guard because SQLite errors rather than shrugging when the column is
    // already there.
    bool hasColumn(const std::string& table, const std::string& column);

    long long lastInsertRowId();

    sqlite3* handle() const { return db_; }
    std::mutex& mutex() { return mutex_; }

private:
    sqlite3* db_ = nullptr;
    std::mutex mutex_;
};
