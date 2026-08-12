#include "EmployeeController.h"

#include <nlohmann/json.hpp>

#include "../utils/JsonResponse.h"

using json = nlohmann::json;

namespace {

Employee employeeFromJson(const json& body) {
    Employee e;
    e.employee_code = body.value("employee_code", "");
    e.full_name = body.value("full_name", "");
    e.citizen_id = body.value("citizen_id", "");
    e.birthday = body.value("birthday", "");
    e.department = body.value("department", "");
    e.position = body.value("position", "");
    e.phone = body.value("phone", "");
    e.gender = body.value("gender", "");
    e.status = body.value("status", 1);
    return e;
}

}  // namespace

json EmployeeController::withRole(const Employee& employee) const {
    // Role, start_date and expiry_date are not stored on the employee -- they come
    // from config, keyed by employee_code (spec.md D3). Merged in here so the admin
    // UI can show who is a contractor; the Employee model stays an honest picture
    // of the table.
    json body = employee.toJson();
    const auto resolved = profileSource_.resolve(employee.employee_code);
    body["role"] = resolved.role;
    body["start_date"] = resolved.start_date;
    body["expiry_date"] = resolved.expiry_date;
    return body;
}

void EmployeeController::registerRoutes(httplib::Server& server) {
    server.Get("/api/employees", [this](const httplib::Request& req, httplib::Response& res) {
        EmployeeListOptions opts;
        opts.search = req.get_param_value("search");
        opts.sortBy = req.has_param("sort_by") ? req.get_param_value("sort_by") : "id";
        opts.sortDir = req.has_param("sort_dir") ? req.get_param_value("sort_dir") : "asc";
        opts.department = req.get_param_value("department");
        opts.status = req.get_param_value("status");

        auto employees = employeeService_.list(opts);
        json arr = json::array();
        for (auto& e : employees) arr.push_back(withRole(e));
        JsonResponse::ok(res, arr);
    });

    server.Get(R"(/api/employees/(\d+))", [this](const httplib::Request& req, httplib::Response& res) {
        long long id = std::stoll(req.matches[1]);
        auto employee = employeeService_.getById(id);
        if (!employee.has_value()) {
            JsonResponse::error(res, 404, "Employee not found");
            return;
        }
        JsonResponse::ok(res, withRole(*employee));
    });

    server.Get(R"(/api/employees/(\d+)/history)",
               [this](const httplib::Request& req, httplib::Response& res) {
                   long long id = std::stoll(req.matches[1]);
                   auto history = cardService_.historyForEmployee(id);
                   json arr = json::array();
                   for (auto& h : history) arr.push_back(h.toJson());
                   JsonResponse::ok(res, arr);
               });

    server.Post("/api/employees", [this](const httplib::Request& req, httplib::Response& res) {
        json body;
        try {
            body = json::parse(req.body);
        } catch (const std::exception&) {
            JsonResponse::error(res, 400, "Invalid JSON body");
            return;
        }

        Employee input = employeeFromJson(body);
        if (input.employee_code.empty() || input.full_name.empty() || input.citizen_id.empty()) {
            JsonResponse::error(res, 400, "employee_code, full_name and citizen_id are required");
            return;
        }

        try {
            Employee created = employeeService_.create(input);
            JsonResponse::ok(res, created.toJson(), "Employee created", 201);
        } catch (const std::runtime_error& e) {
            if (std::string(e.what()) == "DUPLICATE_CODE") {
                JsonResponse::error(res, 409, "Employee code already exists");
            } else {
                JsonResponse::error(res, 500, "Internal Server Error");
            }
        }
    });

    server.Put(R"(/api/employees/(\d+))", [this](const httplib::Request& req, httplib::Response& res) {
        long long id = std::stoll(req.matches[1]);
        json body;
        try {
            body = json::parse(req.body);
        } catch (const std::exception&) {
            JsonResponse::error(res, 400, "Invalid JSON body");
            return;
        }

        Employee input = employeeFromJson(body);
        if (input.full_name.empty() || input.citizen_id.empty()) {
            JsonResponse::error(res, 400, "full_name and citizen_id are required");
            return;
        }

        if (!employeeService_.update(id, input)) {
            JsonResponse::error(res, 404, "Employee not found");
            return;
        }
        auto updated = employeeService_.getById(id);
        JsonResponse::ok(res, updated->toJson(), "Employee updated");
    });

    server.Delete(R"(/api/employees/(\d+))",
                  [this](const httplib::Request& req, httplib::Response& res) {
                      long long id = std::stoll(req.matches[1]);
                      if (!employeeService_.softDelete(id)) {
                          JsonResponse::error(res, 404, "Employee not found");
                          return;
                      }
                      JsonResponse::ok(res, json::object(), "Employee deleted");
                  });
}
