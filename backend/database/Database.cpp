#include "Database.h"

#include <stdexcept>

Database::Database(const std::string& path) {
    if (sqlite3_open(path.c_str(), &db_) != SQLITE_OK) {
        std::string msg = sqlite3_errmsg(db_);
        sqlite3_close(db_);
        db_ = nullptr;
        throw std::runtime_error("Failed to open database at " + path + ": " + msg);
    }
    sqlite3_busy_timeout(db_, 5000);
    exec("PRAGMA foreign_keys = ON;");
    exec("PRAGMA journal_mode = WAL;");
}

Database::~Database() {
    if (db_) sqlite3_close(db_);
}

void Database::exec(const std::string& sql) {
    char* errMsg = nullptr;
    if (sqlite3_exec(db_, sql.c_str(), nullptr, nullptr, &errMsg) != SQLITE_OK) {
        std::string msg = errMsg ? errMsg : "unknown error";
        sqlite3_free(errMsg);
        throw std::runtime_error("SQL exec failed: " + msg + "\nQuery: " + sql);
    }
}

long long Database::lastInsertRowId() {
    return sqlite3_last_insert_rowid(db_);
}

bool Database::hasColumn(const std::string& table, const std::string& column) {
    Statement stmt(db_, "SELECT COUNT(*) FROM pragma_table_info(?) WHERE name = ?");
    stmt.bind(1, table);
    stmt.bind(2, column);
    if (!stmt.step()) return false;
    return stmt.getInt(0) > 0;
}

void Database::initSchema() {
    exec(R"sql(
        CREATE TABLE IF NOT EXISTS employees (
            id              INTEGER PRIMARY KEY AUTOINCREMENT,
            employee_code   TEXT NOT NULL UNIQUE,
            full_name       TEXT NOT NULL,
            citizen_id      TEXT NOT NULL,
            birthday        TEXT,
            department      TEXT,
            position        TEXT,
            phone           TEXT,
            gender          TEXT NOT NULL DEFAULT '',
            role            TEXT NOT NULL DEFAULT 'employee',
            contract_start  TEXT NOT NULL DEFAULT '',
            contract_end    TEXT NOT NULL DEFAULT '',
            status          INTEGER NOT NULL DEFAULT 1,
            deleted_at      DATETIME,
            created_at      DATETIME NOT NULL DEFAULT (datetime('now')),
            updated_at      DATETIME NOT NULL DEFAULT (datetime('now'))
        );
    )sql");

    // The statement above does nothing on a database that already has the table,
    // so the column has to be added explicitly for every existing install. Empty
    // means "not recorded" -- every row that predates this column is in that
    // state, and there is no honest way to guess which.
    if (!hasColumn("employees", "gender")) {
        exec("ALTER TABLE employees ADD COLUMN gender TEXT NOT NULL DEFAULT '';");
    }

    // Role and the contract window moved out of config/user_profile.json and onto
    // the row, 2026-08-12. They are typed by a person, exactly like gender, and
    // keeping two hand-entered facts about the same employee in two different
    // places is how they end up disagreeing. 'employee' is the safe default: it
    // grants nothing and expires never, so a row that predates this column cannot
    // silently become a contractor.
    if (!hasColumn("employees", "role")) {
        exec("ALTER TABLE employees ADD COLUMN role TEXT NOT NULL DEFAULT 'employee';");
    }
    if (!hasColumn("employees", "contract_start")) {
        exec("ALTER TABLE employees ADD COLUMN contract_start TEXT NOT NULL DEFAULT '';");
    }
    if (!hasColumn("employees", "contract_end")) {
        exec("ALTER TABLE employees ADD COLUMN contract_end TEXT NOT NULL DEFAULT '';");
    }

    exec("CREATE INDEX IF NOT EXISTS idx_employees_citizen_id ON employees(citizen_id);");
    exec("CREATE INDEX IF NOT EXISTS idx_employees_employee_code ON employees(employee_code);");

    exec(R"sql(
        CREATE TABLE IF NOT EXISTS cards (
            id              INTEGER PRIMARY KEY AUTOINCREMENT,
            employee_id     INTEGER NOT NULL REFERENCES employees(id),
            card_uid        TEXT NOT NULL,
            active          INTEGER NOT NULL DEFAULT 1,
            register_time   DATETIME NOT NULL DEFAULT (datetime('now')),
            machine_id      TEXT
        );
    )sql");

    exec("CREATE INDEX IF NOT EXISTS idx_cards_employee_id ON cards(employee_id);");
    exec("CREATE INDEX IF NOT EXISTS idx_cards_card_uid ON cards(card_uid);");
    // One active card per employee.
    exec(R"sql(
        CREATE UNIQUE INDEX IF NOT EXISTS idx_cards_one_active_per_employee
        ON cards(employee_id) WHERE active = 1;
    )sql");

    exec(R"sql(
        CREATE TABLE IF NOT EXISTS card_history (
            id              INTEGER PRIMARY KEY AUTOINCREMENT,
            employee_id     INTEGER NOT NULL,
            card_uid        TEXT NOT NULL,
            action          TEXT NOT NULL,
            reason          TEXT,
            machine_id      TEXT,
            timestamp       DATETIME NOT NULL DEFAULT (datetime('now'))
        );
    )sql");

    exec("CREATE INDEX IF NOT EXISTS idx_card_history_employee_id ON card_history(employee_id);");
    exec("CREATE INDEX IF NOT EXISTS idx_card_history_card_uid ON card_history(card_uid);");

    exec(R"sql(
        CREATE TABLE IF NOT EXISTS api_keys (
            id              INTEGER PRIMARY KEY AUTOINCREMENT,
            gateway_name    TEXT NOT NULL,
            api_key         TEXT NOT NULL UNIQUE,
            description     TEXT,
            enabled         INTEGER NOT NULL DEFAULT 1,
            created_at      DATETIME NOT NULL DEFAULT (datetime('now')),
            updated_at      DATETIME NOT NULL DEFAULT (datetime('now')),
            expired_at      DATETIME
        );
    )sql");

    exec("CREATE INDEX IF NOT EXISTS idx_api_keys_api_key ON api_keys(api_key);");

    exec(R"sql(
        CREATE TABLE IF NOT EXISTS api_key_usage (
            id              INTEGER PRIMARY KEY AUTOINCREMENT,
            api_key_id      INTEGER REFERENCES api_keys(id),
            endpoint        TEXT NOT NULL,
            method          TEXT NOT NULL,
            status_code     INTEGER NOT NULL,
            success         INTEGER NOT NULL,
            timestamp       DATETIME NOT NULL DEFAULT (datetime('now'))
        );
    )sql");

    exec("CREATE INDEX IF NOT EXISTS idx_api_key_usage_api_key_id ON api_key_usage(api_key_id);");

    exec(R"sql(
        CREATE TABLE IF NOT EXISTS rest_log (
            id              INTEGER PRIMARY KEY AUTOINCREMENT,
            timestamp       DATETIME NOT NULL DEFAULT (datetime('now')),
            method          TEXT NOT NULL,
            path            TEXT NOT NULL,
            status_code     INTEGER NOT NULL,
            gateway_name    TEXT,
            request_body    TEXT,
            response_body   TEXT
        );
    )sql");

    exec("CREATE INDEX IF NOT EXISTS idx_rest_log_timestamp ON rest_log(timestamp);");

    exec(R"sql(
        CREATE TABLE IF NOT EXISTS outbox (
            id          INTEGER PRIMARY KEY AUTOINCREMENT,
            event_type  TEXT NOT NULL,
            payload     TEXT NOT NULL,
            created_at  DATETIME NOT NULL DEFAULT (datetime('now')),
            sent_at     DATETIME
        );
    )sql");

    exec("CREATE INDEX IF NOT EXISTS idx_outbox_unsent ON outbox(id) WHERE sent_at IS NULL;");
}
