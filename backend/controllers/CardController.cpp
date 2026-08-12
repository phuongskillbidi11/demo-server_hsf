#include "CardController.h"

#include <nlohmann/json.hpp>

#include "../utils/FormHelper.h"
#include "../utils/JsonResponse.h"

using json = nlohmann::json;

namespace {

void applyStatus(httplib::Response& res, CardOpStatus status, const json& okData) {
    switch (status) {
        case CardOpStatus::OK:
            JsonResponse::ok(res, okData);
            break;
        case CardOpStatus::EMPLOYEE_NOT_FOUND:
            JsonResponse::error(res, 404, "Employee not found");
            break;
        case CardOpStatus::CARD_NOT_FOUND:
            JsonResponse::error(res, 404, "Card not found");
            break;
        case CardOpStatus::CARD_ALREADY_REGISTERED:
            JsonResponse::error(res, 409, "Card is already registered to another employee");
            break;
        case CardOpStatus::EMPLOYEE_ALREADY_HAS_CARD:
            JsonResponse::error(res, 409, "Employee already has an active card");
            break;
    }
}

}  // namespace

void CardController::registerRoutes(httplib::Server& server) {
    server.Post("/api/card/register", [this](const httplib::Request& req, httplib::Response& res) {
        auto key = auth_.authenticate(req, res);
        if (key.has_value()) {
            std::string citizenId = utils::formValue(req, "citizen_id");
            std::string cardUid = utils::formValue(req, "card_uid");
            std::string machineId = utils::formValue(req, "machine_id");

            if (citizenId.empty() || cardUid.empty()) {
                JsonResponse::error(res, 400, "citizen_id and card_uid are required");
            } else {
                auto result = cardService_.registerCard(citizenId, cardUid, machineId);
                applyStatus(res, result.status, json{{"result", "OK"}});
            }
            apiKeyService_.recordUsage(key->id, "/api/card/register", "POST", res.status,
                                        res.status < 400);
        }
        restLog_.record("POST", "/api/card/register", res.status,
                         key.has_value() ? key->gateway_name : "", utils::requestBodyForLog(req),
                         res.body);
    });

    server.Post("/api/card/cancel", [this](const httplib::Request& req, httplib::Response& res) {
        auto key = auth_.authenticate(req, res);
        if (key.has_value()) {
            std::string cardUid = utils::formValue(req, "card_uid");
            std::string reason = utils::formValue(req, "reason");

            if (cardUid.empty()) {
                JsonResponse::error(res, 400, "card_uid is required");
            } else {
                auto result = cardService_.cancelCard(cardUid, reason);
                applyStatus(res, result.status, json{{"result", "OK"}});
            }
            apiKeyService_.recordUsage(key->id, "/api/card/cancel", "POST", res.status,
                                        res.status < 400);
        }
        restLog_.record("POST", "/api/card/cancel", res.status,
                         key.has_value() ? key->gateway_name : "", utils::requestBodyForLog(req),
                         res.body);
    });

    server.Post("/api/card/replace", [this](const httplib::Request& req, httplib::Response& res) {
        auto key = auth_.authenticate(req, res);
        if (key.has_value()) {
            std::string oldUid = utils::formValue(req, "old_card_uid");
            std::string newUid = utils::formValue(req, "new_card_uid");
            std::string machineId = utils::formValue(req, "machine_id");

            if (oldUid.empty() || newUid.empty()) {
                JsonResponse::error(res, 400, "old_card_uid and new_card_uid are required");
            } else {
                auto result = cardService_.replaceCard(oldUid, newUid, machineId);
                applyStatus(res, result.status, json{{"result", "OK"}});
            }
            apiKeyService_.recordUsage(key->id, "/api/card/replace", "POST", res.status,
                                        res.status < 400);
        }
        restLog_.record("POST", "/api/card/replace", res.status,
                         key.has_value() ? key->gateway_name : "", utils::requestBodyForLog(req),
                         res.body);
    });

    // Web UI facing: no API-Key required.
    server.Get("/api/cards", [this](const httplib::Request&, httplib::Response& res) {
        auto cards = cardService_.list();
        json arr = json::array();
        for (auto& c : cards) arr.push_back(c.toJson());
        JsonResponse::ok(res, arr);
    });

    server.Get(R"(/api/cards/(.+)/history)", [this](const httplib::Request& req, httplib::Response& res) {
        std::string cardUid = req.matches[1];
        auto history = cardService_.historyForCard(cardUid);
        json arr = json::array();
        for (auto& h : history) arr.push_back(h.toJson());
        JsonResponse::ok(res, arr);
    });

    // Admin-facing equivalents of /api/card/cancel and /api/card/replace,
    // used by the Card Mapping page in the Web UI. Not gated by API-Key
    // since that requirement applies to Gateway traffic, not the admin UI.
    server.Post(R"(/api/cards/(.+)/cancel)", [this](const httplib::Request& req, httplib::Response& res) {
        std::string cardUid = req.matches[1];
        json body = json::object();
        try {
            if (!req.body.empty()) body = json::parse(req.body);
        } catch (const std::exception&) {
        }
        std::string reason = body.value("reason", "");
        auto result = cardService_.cancelCard(cardUid, reason);
        applyStatus(res, result.status, json{{"result", "OK"}});
    });

    server.Post(R"(/api/cards/(.+)/replace)", [this](const httplib::Request& req, httplib::Response& res) {
        std::string oldUid = req.matches[1];
        json body;
        try {
            body = json::parse(req.body);
        } catch (const std::exception&) {
            JsonResponse::error(res, 400, "Invalid JSON body");
            return;
        }
        std::string newUid = body.value("new_card_uid", "");
        std::string machineId = body.value("machine_id", "");
        if (newUid.empty()) {
            JsonResponse::error(res, 400, "new_card_uid is required");
            return;
        }
        auto result = cardService_.replaceCard(oldUid, newUid, machineId);
        applyStatus(res, result.status, json{{"card_uid", newUid}});
    });
}
