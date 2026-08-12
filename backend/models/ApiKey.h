#pragma once

#include <nlohmann/json.hpp>
#include <string>

struct ApiKey {
    long long id = 0;
    std::string gateway_name;
    std::string api_key;
    std::string description;
    bool enabled = true;
    std::string created_at;
    std::string updated_at;
    std::string expired_at;

    nlohmann::json toJson() const {
        return nlohmann::json{
            {"id", id},
            {"gateway_name", gateway_name},
            {"api_key", api_key},
            {"description", description},
            {"enabled", enabled},
            {"created_at", created_at},
            {"updated_at", updated_at},
            {"expired_at", expired_at},
        };
    }
};
