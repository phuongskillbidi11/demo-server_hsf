#pragma once

#include "Database.h"

// RAII wrapper around BEGIN IMMEDIATE / COMMIT / ROLLBACK.
//
// Without this, every statement autocommits on its own. The database mutex
// serialises callers but does not make a group of writes atomic, so a crash
// between two of them leaves the database internally inconsistent -- an issued
// card with no outbox event, or an outbox row whose payload was never filled in.
//
// The destructor rolls back unless commit() was called, so an early return or a
// thrown exception cannot leave a half-written transaction behind. That also
// makes a throw truthful: the caller is told the operation failed and nothing
// was written, rather than being told it failed while the card exists.
//
// BEGIN IMMEDIATE rather than BEGIN: it takes the write lock up front instead of
// discovering at COMMIT time that another writer got there first.
class Transaction {
public:
    explicit Transaction(Database& db) : db_(db) { db_.exec("BEGIN IMMEDIATE;"); }

    ~Transaction() {
        if (committed_) return;
        // Nothing useful can be done if the rollback itself fails, and throwing
        // from a destructor would terminate the process.
        try {
            db_.exec("ROLLBACK;");
        } catch (...) {
        }
    }

    Transaction(const Transaction&) = delete;
    Transaction& operator=(const Transaction&) = delete;

    void commit() {
        db_.exec("COMMIT;");
        committed_ = true;
    }

private:
    Database& db_;
    bool committed_ = false;
};
