#include "CardService.h"

#include <algorithm>
#include <stdexcept>
#include <string>

#include "OutboxService.h"
#include "../database/Transaction.h"
#include "../models/UserProfile.h"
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

std::string toIsoUtc(std::string timestamp) {
    std::replace(timestamp.begin(), timestamp.end(), ' ', 'T');
    timestamp += 'Z';
    return timestamp;
}

// The seven-field contract, built from a card row already loaded. Used by cancel
// and replace, which cannot look the row up again -- one deletes it and the other
// deactivates it before the event is written.
UserProfile profileFromCard(const Card& card) {
    return UserProfile{card.employee_name,
                       card.card_uid,
                       card.employee_gender,
                       card.employee_role,
                       toIsoUtc(card.register_time),
                       card.employee_contract_start,
                       card.employee_contract_end};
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

    Card card;
    {
        Statement find(db_.handle(),
                       std::string(kListSelect) + "WHERE c.card_uid = ? AND c.active = 1");
        find.bind(1, cardUid);
        if (!find.step()) return {CardOpStatus::CARD_NOT_FOUND, {}};
        card = mapCardRow(find);
    }

    Transaction transaction(db_);

    logHistory(card.employee_id, cardUid, "CANCEL", reason, card.machine_id);

    // Built from the card already in hand. Re-reading it here would find nothing:
    // the DELETE below removes the row outright, and a lookup keyed on active = 1
    // would already miss it.
    outbox_.enqueueCardCancelled(profileFromCard(card), reason);

    Statement del(db_.handle(), "DELETE FROM cards WHERE id = ?");
    del.bind(1, card.id);
    del.step();

    transaction.commit();
    return {CardOpStatus::OK, card};
}

CardOpResult CardService::replaceCard(const std::string& oldCardUid,
                                       const std::string& newCardUid,
                                       const std::string& machineId) {
    std::lock_guard<std::mutex> lock(db_.mutex());

    Card oldCard;
    {
        Statement find(db_.handle(),
                       std::string(kListSelect) + "WHERE c.card_uid = ? AND c.active = 1");
        find.bind(1, oldCardUid);
        if (!find.step()) return {CardOpStatus::CARD_NOT_FOUND, {}};
        oldCard = mapCardRow(find);
    }

    {
        Statement dupCard(db_.handle(), "SELECT id FROM cards WHERE card_uid = ? AND active = 1");
        dupCard.bind(1, newCardUid);
        if (dupCard.step()) return {CardOpStatus::CARD_ALREADY_REGISTERED, {}};
    }

    // Retiring one card and issuing another is one act. Without the transaction a
    // crash between the two leaves the person with no active card at all.
    Transaction transaction(db_);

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

    // Same trap as registerCard had: logHistory and the outbox both INSERT, and
    // each moves lastInsertRowId to its own table. Capture the card's id now.
    const long long newCardId = db_.lastInsertRowId();

    logHistory(oldCard.employee_id, newCardUid, "REPLACE",
               "Replaced from " + oldCardUid, machineId);

    UserProfile profile = profileFromCard(oldCard);
    profile.card_uid = newCardUid;
    profile.issued_at = toIsoUtc(now);
    outbox_.enqueueCardReplaced(profile, oldCardUid);

    Card newCard;
    {
        Statement fetch(db_.handle(), std::string(kListSelect) + "WHERE c.id = ?");
        fetch.bind(1, newCardId);
        if (!fetch.step()) {
            throw std::runtime_error("replacement card " + std::to_string(newCardId) +
                                     " vanished between insert and read-back");
        }
        newCard = mapCardRow(fetch);
    }

    transaction.commit();
    return {CardOpStatus::OK, newCard};
}
