#include "CitizenController.h"

#include <nlohmann/json.hpp>

#include "../utils/FormHelper.h"
#include "../utils/JsonResponse.h"

using json = nlohmann::json;

void CitizenController::registerRoutes(httplib::Server& server) {
    server.Post("/api/citizen/verify", [this](const httplib::Request& req, httplib::Response& res) {
        auto key = auth_.authenticate(req, res);
        if (!key.has_value()) {
            restLog_.record("POST", "/api/citizen/verify", 401, "", utils::requestBodyForLog(req),
                             res.body);
            return;
        }

        std::string citizenId = utils::formValue(req, "citizen_id");
        std::string machineId = utils::formValue(req, "machine_id");

        if (citizenId.empty()) {
            JsonResponse::error(res, 400, "citizen_id is required");
        } else {
            auto employee = employeeService_.getByCitizenId(citizenId);
            if (!employee.has_value()) {
                JsonResponse::error(res, 404, "Citizen ID not found");
            } else if (!employee->card_uid.empty()) {
                // Already mapped to an active card: fail here so the machine never
                // asks for a card read that /api/card/register would reject anyway.
                JsonResponse::error(res, 409, "Employee already has an active card");
            } else {
                JsonResponse::ok(res, json{{"result", "OK"},
                                            {"employee_id", employee->employee_code},
                                            {"employee_name", employee->full_name}});
            }
        }

        restLog_.record("POST", "/api/citizen/verify", res.status, key->gateway_name,
                         utils::requestBodyForLog(req), res.body);
        apiKeyService_.recordUsage(key->id, "/api/citizen/verify", "POST", res.status,
                                    res.status < 400);
    });
}
