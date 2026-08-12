#include "DashboardController.h"

#include <nlohmann/json.hpp>

#include "../utils/JsonResponse.h"

using json = nlohmann::json;

namespace {

long long scalarCount(Database& db, const std::string& sql) {
    std::lock_guard<std::mutex> lock(db.mutex());
    Statement stmt(db.handle(), sql);
    stmt.step();
    return stmt.getInt64(0);
}

}  // namespace

void DashboardController::registerRoutes(httplib::Server& server) {
    server.Get("/api/dashboard/stats", [this](const httplib::Request&, httplib::Response& res) {
        long long totalEmployees =
            scalarCount(db_, "SELECT COUNT(*) FROM employees WHERE deleted_at IS NULL");
        long long totalCards = scalarCount(db_, "SELECT COUNT(*) FROM cards WHERE active = 1");
        long long onlineGateways = scalarCount(
            db_,
            "SELECT COUNT(DISTINCT api_key_id) FROM api_key_usage "
            "WHERE timestamp >= datetime('now', '-5 minutes')");
        long long todayRegistrations = scalarCount(
            db_,
            "SELECT COUNT(*) FROM card_history "
            "WHERE action = 'REGISTER' AND date(timestamp) = date('now')");

        JsonResponse::ok(res, json{
                                  {"total_employees", totalEmployees},
                                  {"total_cards", totalCards},
                                  {"online_gateways", onlineGateways},
                                  {"today_registrations", todayRegistrations},
                              });
    });
}
