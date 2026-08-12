#pragma once

#include <nlohmann/json.hpp>
#include <string>

struct Employee {
    long long id = 0;
    std::string employee_code;
    std::string full_name;
    std::string citizen_id;
    std::string birthday;
    std::string department;
    std::string position;
    std::string phone;
    // "male" | "female" | "" (not recorded). ASCII on the wire; "Nam"/"Nu" is
    // presentation. Empty is a real state, not a placeholder: every row created
    // before this field existed has it, and the locker client has to decide what
    // to do about that rather than being handed a guess.
    std::string gender;
    // "employee" | "contractor". A contractor carries a validity window; an
    // employee carries neither date. Enforced in EmployeeController, not here,
    // because the model is a picture of the row and not a rulebook.
    std::string role = "employee";
    std::string contract_start;  // ISO 8601 "YYYY-MM-DD", empty for employees
    std::string contract_end;    // ISO 8601 "YYYY-MM-DD", empty for employees
    int status = 1;  // 1 = active, 0 = inactive
    std::string created_at;
    std::string updated_at;

    // Populated by joins, not stored on this table.
    std::string card_uid;
    std::string card_status;
    std::string registration_time;

    nlohmann::json toJson() const {
        return nlohmann::json{
            {"id", id},
            {"employee_code", employee_code},
            {"full_name", full_name},
            {"citizen_id", citizen_id},
            {"birthday", birthday},
            {"department", department},
            {"position", position},
            {"phone", phone},
            {"gender", gender},
            {"role", role},
            {"start_date", contract_start},
            {"expiry_date", contract_end},
            {"status", status},
            {"card_uid", card_uid},
            {"card_status", card_status},
            {"registration_time", registration_time},
            {"created_at", created_at},
            {"updated_at", updated_at},
        };
    }
};
