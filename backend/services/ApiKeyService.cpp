#include "ApiKeyService.h"

#include "../utils/Random.h"
#include "../utils/Time.h"

namespace {
const char* kSelect =
    "SELECT id, gateway_name, api_key, description, enabled, created_at, updated_at, expired_at "
    "FROM api_keys ";
}

ApiKey ApiKeyService::mapRow(Statement& stmt) {
    ApiKey k;
    k.id = stmt.getInt64(0);
    k.gateway_name = stmt.getText(1);
    k.api_key = stmt.getText(2);
    k.description = stmt.getText(3);
    k.enabled = stmt.getInt(4) != 0;
    k.created_at = stmt.getText(5);
    k.updated_at = stmt.getText(6);
    k.expired_at = stmt.isNull(7) ? "" : stmt.getText(7);
    return k;
}

std::vector<ApiKey> ApiKeyService::list() {
    std::lock_guard<std::mutex> lock(db_.mutex());
    Statement stmt(db_.handle(), std::string(kSelect) + "ORDER BY created_at DESC");
    std::vector<ApiKey> results;
    while (stmt.step()) results.push_back(mapRow(stmt));
    return results;
}

std::optional<ApiKey> ApiKeyService::getById(long long id) {
    std::lock_guard<std::mutex> lock(db_.mutex());
    Statement stmt(db_.handle(), std::string(kSelect) + "WHERE id = ?");
    stmt.bind(1, id);
    if (!stmt.step()) return std::nullopt;
    return mapRow(stmt);
}

ApiKey ApiKeyService::create(const std::string& gatewayName, const std::string& description,
                              const std::string& expiredAt) {
    std::lock_guard<std::mutex> lock(db_.mutex());

    std::string key = utils::generateApiKey();
    std::string now = utils::nowTimestamp();

    Statement stmt(db_.handle(), R"sql(
        INSERT INTO api_keys (gateway_name, api_key, description, enabled, created_at, updated_at, expired_at)
        VALUES (?, ?, ?, 1, ?, ?, ?)
    )sql");
    stmt.bind(1, gatewayName);
    stmt.bind(2, key);
    stmt.bind(3, description);
    stmt.bind(4, now);
    stmt.bind(5, now);
    if (expiredAt.empty()) {
        stmt.bindNull(6);
    } else {
        stmt.bind(6, expiredAt);
    }
    stmt.step();

    ApiKey created;
    created.id = db_.lastInsertRowId();
    created.gateway_name = gatewayName;
    created.api_key = key;
    created.description = description;
    created.enabled = true;
    created.created_at = now;
    created.updated_at = now;
    created.expired_at = expiredAt;
    return created;
}

std::optional<ApiKey> ApiKeyService::regenerate(long long id) {
    std::lock_guard<std::mutex> lock(db_.mutex());

    std::string key = utils::generateApiKey();
    std::string now = utils::nowTimestamp();

    Statement stmt(db_.handle(), "UPDATE api_keys SET api_key = ?, updated_at = ? WHERE id = ?");
    stmt.bind(1, key);
    stmt.bind(2, now);
    stmt.bind(3, id);
    stmt.step();

    if (sqlite3_changes(db_.handle()) == 0) return std::nullopt;

    Statement fetch(db_.handle(), std::string(kSelect) + "WHERE id = ?");
    fetch.bind(1, id);
    fetch.step();
    return mapRow(fetch);
}

bool ApiKeyService::setEnabled(long long id, bool enabled) {
    std::lock_guard<std::mutex> lock(db_.mutex());
    Statement stmt(db_.handle(), "UPDATE api_keys SET enabled = ?, updated_at = ? WHERE id = ?");
    stmt.bind(1, enabled ? 1 : 0);
    stmt.bind(2, utils::nowTimestamp());
    stmt.bind(3, id);
    stmt.step();
    return sqlite3_changes(db_.handle()) > 0;
}

bool ApiKeyService::remove(long long id) {
    std::lock_guard<std::mutex> lock(db_.mutex());
    Statement stmt(db_.handle(), "DELETE FROM api_keys WHERE id = ?");
    stmt.bind(1, id);
    stmt.step();
    return sqlite3_changes(db_.handle()) > 0;
}

std::optional<ApiKey> ApiKeyService::validate(const std::string& rawKey) {
    if (rawKey.empty()) return std::nullopt;

    std::lock_guard<std::mutex> lock(db_.mutex());
    Statement stmt(db_.handle(), std::string(kSelect) +
                                      "WHERE api_key = ? AND enabled = 1 "
                                      "AND (expired_at IS NULL OR expired_at > ?)");
    stmt.bind(1, rawKey);
    stmt.bind(2, utils::nowTimestamp());
    if (!stmt.step()) return std::nullopt;
    return mapRow(stmt);
}

void ApiKeyService::recordUsage(long long apiKeyId, const std::string& endpoint,
                                 const std::string& method, int statusCode, bool success) {
    std::lock_guard<std::mutex> lock(db_.mutex());
    Statement stmt(db_.handle(), R"sql(
        INSERT INTO api_key_usage (api_key_id, endpoint, method, status_code, success, timestamp)
        VALUES (?, ?, ?, ?, ?, ?)
    )sql");
    stmt.bind(1, apiKeyId);
    stmt.bind(2, endpoint);
    stmt.bind(3, method);
    stmt.bind(4, statusCode);
    stmt.bind(5, success ? 1 : 0);
    stmt.bind(6, utils::nowTimestamp());
    stmt.step();
}

nlohmann::json ApiKeyService::usageHistory(long long apiKeyId, int limit) {
    std::lock_guard<std::mutex> lock(db_.mutex());
    Statement stmt(db_.handle(), R"sql(
        SELECT endpoint, method, status_code, success, timestamp
        FROM api_key_usage WHERE api_key_id = ? ORDER BY timestamp DESC LIMIT ?
    )sql");
    stmt.bind(1, apiKeyId);
    stmt.bind(2, limit);

    nlohmann::json arr = nlohmann::json::array();
    while (stmt.step()) {
        arr.push_back({
            {"endpoint", stmt.getText(0)},
            {"method", stmt.getText(1)},
            {"status_code", stmt.getInt(2)},
            {"success", stmt.getInt(3) != 0},
            {"timestamp", stmt.getText(4)},
        });
    }
    return arr;
}
