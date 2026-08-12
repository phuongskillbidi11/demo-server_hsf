#pragma once

#include <nlohmann/json.hpp>
#include <string>

#include "../database/Database.h"

// Records every gateway-facing REST request/response for the "REST Log"
// viewer in the Gateway Test page.
class RestLogService {
public:
    explicit RestLogService(Database& db) : db_(db) {}

    void record(const std::string& method, const std::string& path, int statusCode,
                const std::string& gatewayName, const std::string& requestBody,
                const std::string& responseBody);

    nlohmann::json recent(int limit = 200);
    void clear();

private:
    Database& db_;
};
