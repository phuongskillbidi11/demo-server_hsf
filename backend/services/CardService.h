#pragma once

#include <optional>
#include <string>
#include <vector>

#include "../database/Database.h"
#include "../models/Card.h"

class OutboxService;

enum class CardOpStatus {
    OK,
    EMPLOYEE_NOT_FOUND,
    CARD_NOT_FOUND,
    CARD_ALREADY_REGISTERED,
    EMPLOYEE_ALREADY_HAS_CARD,
};

struct CardOpResult {
    CardOpStatus status;
    Card card;
};

class CardService {
public:
    CardService(Database& db, OutboxService& outbox) : db_(db), outbox_(outbox) {}

    std::vector<Card> list();
    std::vector<CardHistoryEntry> historyForEmployee(long long employeeId);
    std::vector<CardHistoryEntry> historyForCard(const std::string& cardUid);

    // The employee is looked up by citizen_id (as sent by the gateway after reading the citizen card).
    CardOpResult registerCard(const std::string& citizenId, const std::string& cardUid,
                               const std::string& machineId);

    CardOpResult cancelCard(const std::string& cardUid, const std::string& reason);

    CardOpResult replaceCard(const std::string& oldCardUid, const std::string& newCardUid,
                              const std::string& machineId);

private:
    Database& db_;
    OutboxService& outbox_;

    void logHistory(long long employeeId, const std::string& cardUid, const std::string& action,
                     const std::string& reason, const std::string& machineId);
};
