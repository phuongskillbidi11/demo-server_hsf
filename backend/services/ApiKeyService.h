#pragma once

#include <nlohmann/json.hpp>
#include <optional>
#include <string>
#include <vector>

#include "../database/Database.h"
#include "../models/ApiKey.h"

class ApiKeyService {
public:
    explicit ApiKeyService(Database& db) : db_(db) {}

    std::vector<ApiKey> list();
    std::optional<ApiKey> getById(long long id);

    // expiredAt may be empty for "never expires".
    ApiKey create(const std::string& gatewayName, const std::string& description,
                  const std::string& expiredAt);

    // Returns the updated key, or nullopt if the id doesn't exist.
    std::optional<ApiKey> regenerate(long long id);

    bool setEnabled(long long id, bool enabled);
    bool remove(long long id);

    // Validates a raw API-Key header value against the store: must exist,
    // be enabled, and not be expired. Returns nullopt otherwise.
    std::optional<ApiKey> validate(const std::string& rawKey);

    void recordUsage(long long apiKeyId, const std::string& endpoint, const std::string& method,
                      int statusCode, bool success);

    nlohmann::json usageHistory(long long apiKeyId, int limit = 100);

private:
    Database& db_;

    ApiKey mapRow(Statement& stmt);
};
