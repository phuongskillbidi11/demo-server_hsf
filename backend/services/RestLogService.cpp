#include "RestLogService.h"

#include "../utils/Time.h"

void RestLogService::record(const std::string& method, const std::string& path, int statusCode,
                             const std::string& gatewayName, const std::string& requestBody,
                             const std::string& responseBody) {
    std::lock_guard<std::mutex> lock(db_.mutex());
    Statement stmt(db_.handle(), R"sql(
        INSERT INTO rest_log (timestamp, method, path, status_code, gateway_name, request_body, response_body)
        VALUES (?, ?, ?, ?, ?, ?, ?)
    )sql");
    stmt.bind(1, utils::nowTimestamp());
    stmt.bind(2, method);
    stmt.bind(3, path);
    stmt.bind(4, statusCode);
    stmt.bind(5, gatewayName);
    stmt.bind(6, requestBody);
    stmt.bind(7, responseBody);
    stmt.step();
}

nlohmann::json RestLogService::recent(int limit) {
    std::lock_guard<std::mutex> lock(db_.mutex());
    Statement stmt(db_.handle(), R"sql(
        SELECT id, timestamp, method, path, status_code, gateway_name, request_body, response_body
        FROM rest_log ORDER BY id DESC LIMIT ?
    )sql");
    stmt.bind(1, limit);

    nlohmann::json arr = nlohmann::json::array();
    while (stmt.step()) {
        arr.push_back({
            {"id", stmt.getInt64(0)},
            {"timestamp", stmt.getText(1)},
            {"method", stmt.getText(2)},
            {"path", stmt.getText(3)},
            {"status_code", stmt.getInt(4)},
            {"gateway_name", stmt.getText(5)},
            {"request_body", stmt.getText(6)},
            {"response_body", stmt.getText(7)},
        });
    }
    return arr;
}

void RestLogService::clear() {
    std::lock_guard<std::mutex> lock(db_.mutex());
    db_.exec("DELETE FROM rest_log");
}
