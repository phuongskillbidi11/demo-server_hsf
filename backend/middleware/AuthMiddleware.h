#pragma once

#include <httplib.h>
#include <optional>

#include "../models/ApiKey.h"
#include "../services/ApiKeyService.h"

// Validates the "API-Key" header on gateway-facing endpoints (citizen
// verify, card register/cancel/replace). Web UI management endpoints
// (employee CRUD, api-key management, dashboard) are not gated by this,
// since they're served to the local admin UI rather than the Gateway.
class AuthMiddleware {
public:
    explicit AuthMiddleware(ApiKeyService& apiKeyService) : apiKeyService_(apiKeyService) {}

    // On success, returns the matched ApiKey. On failure, writes a 401 JSON
    // body to `res` and returns nullopt -- caller should stop processing.
    std::optional<ApiKey> authenticate(const httplib::Request& req, httplib::Response& res) {
        std::string headerKey = req.get_header_value("API-Key");
        auto key = apiKeyService_.validate(headerKey);
        if (!key.has_value()) {
            res.status = 401;
            res.set_content(
                R"({"success":false,"code":401,"message":"Invalid API-Key"})", "application/json");
            return std::nullopt;
        }
        return key;
    }

private:
    ApiKeyService& apiKeyService_;
};
