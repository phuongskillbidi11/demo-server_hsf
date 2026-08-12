#include "EmployeeController.h"

#include <cctype>
#include <cstddef>
#include <nlohmann/json.hpp>
#include <string>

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
    e.role = body.value("role", "employee");
    e.contract_start = body.value("start_date", "");
    e.contract_end = body.value("expiry_date", "");
    e.status = body.value("status", 1);
    return e;
}

bool isIsoDate(const std::string& value) {
    if (value.size() != 10 || value[4] != '-' || value[7] != '-') return false;
    for (std::size_t i = 0; i < value.size(); ++i) {
        if (i == 4 || i == 7) continue;
        if (!std::isdigit(static_cast<unsigned char>(value[i]))) return false;
    }
    return true;
}

// Returns an error message, or empty when the employee is coherent.
//
// These are the four rules that used to live in UserProfileSource's config
// loader. They did not stop being necessary when the data moved onto the row --
// they moved with it. A contractor with no end date never expires, and a window
// that ends before it starts is nonsense that some later comparison will read as
// "expired" or "not yet valid" depending on which way it happens to be written.
std::string validateRole(const Employee& e) {
    if (e.role != "employee" && e.role != "contractor") {
        return "role must be 'employee' or 'contractor'";
    }
    if (e.role == "employee") {
        if (!e.contract_start.empty() || !e.contract_end.empty()) {
            return "an employee must not carry a contract window";
        }
        return "";
    }
    if (e.contract_start.empty() || e.contract_end.empty()) {
        return "a contractor needs both start_date and expiry_date";
    }
    if (!isIsoDate(e.contract_start) || !isIsoDate(e.contract_end)) {
        return "dates must be YYYY-MM-DD";
    }
    if (e.contract_start > e.contract_end) {
        return "start_date is after expiry_date";
    }
    return "";
}

}  // namespace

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
        for (auto& e : employees) arr.push_back(e.toJson());
        JsonResponse::ok(res, arr);
    });

    server.Get(R"(/api/employees/(\d+))", [this](const httplib::Request& req, httplib::Response& res) {
        long long id = std::stoll(req.matches[1]);
        auto employee = employeeService_.getById(id);
        if (!employee.has_value()) {
            JsonResponse::error(res, 404, "Employee not found");
            return;
        }
        JsonResponse::ok(res, employee->toJson());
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
        const std::string roleError = validateRole(input);
        if (!roleError.empty()) {
            JsonResponse::error(res, 400, roleError);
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
        const std::string roleError = validateRole(input);
        if (!roleError.empty()) {
            JsonResponse::error(res, 400, roleError);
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

