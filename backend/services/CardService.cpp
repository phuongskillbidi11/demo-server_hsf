#include "CardService.h"

#include <stdexcept>
#include <string>

#include "OutboxService.h"
#include "../database/Transaction.h"
#include "../utils/Time.h"

namespace {

const char* kListSelect =
    "SELECT c.id, c.employee_id, c.card_uid, c.active, c.register_time, c.machine_id, "
    "e.employee_code, e.full_name, e.citizen_id, e.gender, "
    "e.role, e.contract_start, e.contract_end "
    "FROM cards c JOIN employees e ON e.id = c.employee_id ";

Card mapCardRow(Statement& stmt) {
    Card c;
    c.id = stmt.getInt64(0);
    c.employee_id = stmt.getInt64(1);
    c.card_uid = stmt.getText(2);
    c.active = stmt.getInt(3) != 0;
    c.register_time = stmt.getText(4);
    c.machine_id = stmt.getText(5);
    c.employee_code = stmt.getText(6);
    c.employee_name = stmt.getText(7);
    c.citizen_id = stmt.getText(8);
    c.employee_gender = stmt.getText(9);
    c.employee_role = stmt.getText(10);
    c.employee_contract_start = stmt.getText(11);
    c.employee_contract_end = stmt.getText(12);
    return c;
}

CardHistoryEntry mapHistoryRow(Statement& stmt) {
    CardHistoryEntry h;
    h.id = stmt.getInt64(0);
    h.employee_id = stmt.getInt64(1);
    h.card_uid = stmt.getText(2);
    h.action = stmt.getText(3);
    h.reason = stmt.getText(4);
    h.machine_id = stmt.getText(5);
    h.timestamp = stmt.getText(6);
    return h;
}

}  // namespace

void CardService::logHistory(long long employeeId, const std::string& cardUid,
                              const std::string& action, const std::string& reason,
                              const std::string& machineId) {
    Statement stmt(db_.handle(), R"sql(
        INSERT INTO card_history (employee_id, card_uid, action, reason, machine_id, timestamp)
        VALUES (?, ?, ?, ?, ?, ?)
    )sql");
    stmt.bind(1, employeeId);
    stmt.bind(2, cardUid);
    stmt.bind(3, action);
    stmt.bind(4, reason);
    stmt.bind(5, machineId);
    stmt.bind(6, utils::nowTimestamp());
    stmt.step();
}

std::vector<Card> CardService::list() {
    std::lock_guard<std::mutex> lock(db_.mutex());
    Statement stmt(db_.handle(), std::string(kListSelect) + "ORDER BY c.register_time DESC");
    std::vector<Card> results;
    while (stmt.step()) results.push_back(mapCardRow(stmt));
    return results;
}

std::vector<CardHistoryEntry> CardService::historyForEmployee(long long employeeId) {
    std::lock_guard<std::mutex> lock(db_.mutex());
    Statement stmt(db_.handle(),
                    "SELECT id, employee_id, card_uid, action, reason, machine_id, timestamp "
                    "FROM card_history WHERE employee_id = ? ORDER BY timestamp DESC");
    stmt.bind(1, employeeId);
    std::vector<CardHistoryEntry> results;
    while (stmt.step()) results.push_back(mapHistoryRow(stmt));
    return results;
}

std::vector<CardHistoryEntry> CardService::historyForCard(const std::string& cardUid) {
    std::lock_guard<std::mutex> lock(db_.mutex());
    Statement stmt(db_.handle(),
                    "SELECT id, employee_id, card_uid, action, reason, machine_id, timestamp "
                    "FROM card_history WHERE card_uid = ? ORDER BY timestamp DESC");
    stmt.bind(1, cardUid);
    std::vector<CardHistoryEntry> results;
    while (stmt.step()) results.push_back(mapHistoryRow(stmt));
    return results;
}

CardOpResult CardService::registerCard(const std::string& citizenId, const std::string& cardUid,
                                        const std::string& machineId) {
    std::lock_guard<std::mutex> lock(db_.mutex());

    long long employeeId = 0;
    {
        Statement emp(db_.handle(),
                      "SELECT id FROM employees WHERE citizen_id = ? AND deleted_at IS NULL");
        emp.bind(1, citizenId);
        if (!emp.step()) return {CardOpStatus::EMPLOYEE_NOT_FOUND, {}};
        employeeId = emp.getInt64(0);
    }

    {
        Statement dupCard(db_.handle(), "SELECT id FROM cards WHERE card_uid = ? AND active = 1");
        dupCard.bind(1, cardUid);
        if (dupCard.step()) return {CardOpStatus::CARD_ALREADY_REGISTERED, {}};
    }

    {
        Statement dupEmp(db_.handle(), "SELECT id FROM cards WHERE employee_id = ? AND active = 1");
        dupEmp.bind(1, employeeId);
        if (dupEmp.step()) return {CardOpStatus::EMPLOYEE_ALREADY_HAS_CARD, {}};
    }

    // The card, its history row and its outbox event are one fact. Without this
    // they are three autocommits, and a crash between any two leaves an issued
    // card whose event will never be sent.
    Transaction transaction(db_);

    std::string now = utils::nowTimestamp();
    Statement insert(db_.handle(), R"sql(
        INSERT INTO cards (employee_id, card_uid, active, register_time, machine_id)
        VALUES (?, ?, 1, ?, ?)
    )sql");
    insert.bind(1, employeeId);
    insert.bind(2, cardUid);
    insert.bind(3, now);
    insert.bind(4, machineId);
    insert.step();

    // Capture it now. logHistory and enqueueCardIssued both insert, and each one
    // moves lastInsertRowId to its own table -- reading it after them returns a
    // card_history or outbox id and the fetch below then matches no card at all.
    const long long cardId = db_.lastInsertRowId();

    logHistory(employeeId, cardUid, "REGISTER", "", machineId);
    outbox_.enqueueCardIssued(employeeId, cardUid);   // inside the lock taken above, by design

    Card card;
    {
        // Scoped so the statement is finalised before COMMIT; sqlite refuses to
        // commit while a statement on the connection still has rows pending.
        Statement fetch(db_.handle(), std::string(kListSelect) + "WHERE c.id = ?");
        fetch.bind(1, cardId);
        if (!fetch.step()) {
            throw std::runtime_error("card " + std::to_string(cardId) +
                                     " vanished between insert and read-back");
        }
        card = mapCardRow(fetch);
    }

    transaction.commit();
    return {CardOpStatus::OK, card};
}

CardOpResult CardService::cancelCard(const std::string& cardUid, const std::string& reason) {
    std::lock_guard<std::mutex> lock(db_.mutex());

    Statement find(db_.handle(), std::string(kListSelect) + "WHERE c.card_uid = ? AND c.active = 1");
    find.bind(1, cardUid);
    if (!find.step()) return {CardOpStatus::CARD_NOT_FOUND, {}};
    Card card = mapCardRow(find);

    logHistory(card.employee_id, cardUid, "CANCEL", reason, card.machine_id);

    Statement del(db_.handle(), "DELETE FROM cards WHERE id = ?");
    del.bind(1, card.id);
    del.step();

    return {CardOpStatus::OK, card};
}

CardOpResult CardService::replaceCard(const std::string& oldCardUid,
                                       const std::string& newCardUid,
                                       const std::string& machineId) {
    std::lock_guard<std::mutex> lock(db_.mutex());

    Statement find(db_.handle(), std::string(kListSelect) + "WHERE c.card_uid = ? AND c.active = 1");
    find.bind(1, oldCardUid);
    if (!find.step()) return {CardOpStatus::CARD_NOT_FOUND, {}};
    Card oldCard = mapCardRow(find);

    {
        Statement dupCard(db_.handle(), "SELECT id FROM cards WHERE card_uid = ? AND active = 1");
        dupCard.bind(1, newCardUid);
        if (dupCard.step()) return {CardOpStatus::CARD_ALREADY_REGISTERED, {}};
    }

    Statement deactivate(db_.handle(), "UPDATE cards SET active = 0 WHERE id = ?");
    deactivate.bind(1, oldCard.id);
    deactivate.step();

    std::string now = utils::nowTimestamp();
    Statement insert(db_.handle(), R"sql(
        INSERT INTO cards (employee_id, card_uid, active, register_time, machine_id)
        VALUES (?, ?, 1, ?, ?)
    )sql");
    insert.bind(1, oldCard.employee_id);
    insert.bind(2, newCardUid);
    insert.bind(3, now);
    insert.bind(4, machineId);
    insert.step();

    logHistory(oldCard.employee_id, newCardUid, "REPLACE",
               "Replaced from " + oldCardUid, machineId);

    Statement fetch(db_.handle(), std::string(kListSelect) + "WHERE c.id = ?");
    fetch.bind(1, db_.lastInsertRowId());
    fetch.step();
    return {CardOpStatus::OK, mapCardRow(fetch)};
}
