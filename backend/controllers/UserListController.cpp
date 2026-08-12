#include "UserListController.h"

#include <algorithm>
#include <nlohmann/json.hpp>

#include "../models/UserProfile.h"
#include "../utils/JsonResponse.h"

void UserListController::registerRoutes(httplib::Server& server) {
    server.Get("/api/user_list", [this](const httplib::Request& req, httplib::Response& res) {
        auto key = auth_.authenticate(req, res);
        if (key.has_value()) {
            nlohmann::json arr = nlohmann::json::array();
            for (const Card& card : cardService_.list()) {
                if (!card.active) continue;

                std::string issuedAt = card.register_time;
                std::replace(issuedAt.begin(), issuedAt.end(), ' ', 'T');
                issuedAt += 'Z';

                // Role and the contract window come straight off the employee row
                // now, like gender. There is no second source to disagree with.
                UserProfile profile{card.employee_name,
                                    card.card_uid,
                                    card.employee_gender,
                                    card.employee_role,
                                    issuedAt,
                                    card.employee_contract_start,
                                    card.employee_contract_end};
                arr.push_back(profile.toJson());
            }

            JsonResponse::ok(res, arr);
            apiKeyService_.recordUsage(key->id, "/api/user_list", "GET", res.status,
                                       res.status < 400);
        }
        restLog_.record("GET", "/api/user_list", res.status,
                        key.has_value() ? key->gateway_name : "", "", res.body);
    });
}
