#pragma once

#include <nlohmann/json.hpp>
#include <string>

struct UserProfile {
    std::string username;
    std::string card_uid;
    std::string role;
    std::string issued_at;
    std::string start_date;
    std::string expiry_date;

    nlohmann::json toJson() const {
        return nlohmann::json{
            {"username", username},
            {"card_uid", card_uid},
            {"role", role},
            {"issued_at", issued_at},
            {"start_date", start_date},
            {"expiry_date", expiry_date},
        };
    }
};
