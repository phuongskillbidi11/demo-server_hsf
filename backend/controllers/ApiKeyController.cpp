#include "ApiKeyController.h"

#include <nlohmann/json.hpp>

#include "../utils/JsonResponse.h"

using json = nlohmann::json;

void ApiKeyController::registerRoutes(httplib::Server& server) {
    server.Get("/api/api-keys", [this](const httplib::Request&, httplib::Response& res) {
        auto keys = apiKeyService_.list();
        json arr = json::array();
        for (auto& k : keys) arr.push_back(k.toJson());
        JsonResponse::ok(res, arr);
    });

    server.Get(R"(/api/api-keys/(\d+))", [this](const httplib::Request& req, httplib::Response& res) {
        long long id = std::stoll(req.matches[1]);
        auto key = apiKeyService_.getById(id);
        if (!key.has_value()) {
            JsonResponse::error(res, 404, "API-Key not found");
            return;
        }
        JsonResponse::ok(res, key->toJson());
    });

    server.Get(R"(/api/api-keys/(\d+)/usage)",
               [this](const httplib::Request& req, httplib::Response& res) {
                   long long id = std::stoll(req.matches[1]);
                   JsonResponse::ok(res, apiKeyService_.usageHistory(id));
               });

    server.Post("/api/api-keys", [this](const httplib::Request& req, httplib::Response& res) {
        json body;
        try {
            body = json::parse(req.body);
        } catch (const std::exception&) {
            JsonResponse::error(res, 400, "Invalid JSON body");
            return;
        }

        std::string gatewayName = body.value("gateway_name", "");
        if (gatewayName.empty()) {
            JsonResponse::error(res, 400, "gateway_name is required");
            return;
        }
        std::string description = body.value("description", "");
        std::string expiredAt = body.value("expired_at", "");

        auto created = apiKeyService_.create(gatewayName, description, expiredAt);
        JsonResponse::ok(res, created.toJson(), "API-Key created", 201);
    });

    server.Post(R"(/api/api-keys/(\d+)/regenerate)",
                [this](const httplib::Request& req, httplib::Response& res) {
                    long long id = std::stoll(req.matches[1]);
                    auto updated = apiKeyService_.regenerate(id);
                    if (!updated.has_value()) {
                        JsonResponse::error(res, 404, "API-Key not found");
                        return;
                    }
                    JsonResponse::ok(res, updated->toJson(), "API-Key regenerated");
                });

    server.Post(R"(/api/api-keys/(\d+)/enable)",
                [this](const httplib::Request& req, httplib::Response& res) {
                    long long id = std::stoll(req.matches[1]);
                    if (!apiKeyService_.setEnabled(id, true)) {
                        JsonResponse::error(res, 404, "API-Key not found");
                        return;
                    }
                    JsonResponse::ok(res, apiKeyService_.getById(id)->toJson(), "API-Key enabled");
                });

    server.Post(R"(/api/api-keys/(\d+)/disable)",
                [this](const httplib::Request& req, httplib::Response& res) {
                    long long id = std::stoll(req.matches[1]);
                    if (!apiKeyService_.setEnabled(id, false)) {
                        JsonResponse::error(res, 404, "API-Key not found");
                        return;
                    }
                    JsonResponse::ok(res, apiKeyService_.getById(id)->toJson(), "API-Key disabled");
                });

    server.Delete(R"(/api/api-keys/(\d+))",
                  [this](const httplib::Request& req, httplib::Response& res) {
                      long long id = std::stoll(req.matches[1]);
                      if (!apiKeyService_.remove(id)) {
                          JsonResponse::error(res, 404, "API-Key not found");
                          return;
                      }
                      JsonResponse::ok(res, json::object(), "API-Key deleted");
                  });
}
