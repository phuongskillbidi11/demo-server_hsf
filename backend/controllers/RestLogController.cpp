#include "RestLogController.h"

#include <nlohmann/json.hpp>

#include "../utils/JsonResponse.h"

using json = nlohmann::json;

void RestLogController::registerRoutes(httplib::Server& server) {
    server.Get("/api/logs", [this](const httplib::Request& req, httplib::Response& res) {
        int limit = 200;
        if (req.has_param("limit")) {
            try {
                limit = std::stoi(req.get_param_value("limit"));
            } catch (const std::exception&) {
            }
        }
        JsonResponse::ok(res, restLog_.recent(limit));
    });

    server.Delete("/api/logs", [this](const httplib::Request&, httplib::Response& res) {
        restLog_.clear();
        JsonResponse::ok(res, json::object(), "Log cleared");
    });
}
