#pragma once

#include <nlohmann/json.hpp>
#include <string>

struct Card {
    long long id = 0;
    long long employee_id = 0;
    std::string card_uid;
    bool active = true;
    std::string register_time;
    std::string machine_id;

    // Populated by joins, not stored on this table.
    std::string employee_code;
    std::string employee_name;
    std::string citizen_id;
    std::string employee_gender;
    std::string employee_role;
    std::string employee_contract_start;
    std::string employee_contract_end;

    nlohmann::json toJson() const {
        return nlohmann::json{
            {"id", id},
            {"employee_id", employee_id},
            {"employee_code", employee_code},
            {"employee_name", employee_name},
            {"citizen_id", citizen_id},
            {"card_uid", card_uid},
            {"active", active},
            {"register_time", register_time},
            {"machine_id", machine_id},
        };
    }
};

struct CardHistoryEntry {
    long long id = 0;
    long long employee_id = 0;
    std::string card_uid;
    std::string action;
    std::string reason;
    std::string machine_id;
    std::string timestamp;

    nlohmann::json toJson() const {
        return nlohmann::json{
            {"id", id},
            {"employee_id", employee_id},
            {"card_uid", card_uid},
            {"action", action},
            {"reason", reason},
            {"machine_id", machine_id},
            {"timestamp", timestamp},
        };
    }
};
