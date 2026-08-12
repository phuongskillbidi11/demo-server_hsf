#pragma once

#include <optional>
#include <string>
#include <vector>

#include "../database/Database.h"
#include "../models/Employee.h"

struct EmployeeListOptions {
    std::string search;    // matches employee_code, full_name, citizen_id
    std::string sortBy = "id";      // id, full_name, department, employee_code
    std::string sortDir = "asc";    // asc, desc
    std::string department;         // optional exact-match filter
    std::string status;             // optional exact-match filter ("0" or "1")
};

class EmployeeService {
public:
    explicit EmployeeService(Database& db) : db_(db) {}

    std::vector<Employee> list(const EmployeeListOptions& opts);
    std::optional<Employee> getById(long long id);
    std::optional<Employee> getByCode(const std::string& employeeCode);
    std::optional<Employee> getByCitizenId(const std::string& citizenId);

    // Throws std::runtime_error("DUPLICATE_CODE") if employee_code already exists.
    Employee create(const Employee& input);

    // Returns false if the employee does not exist (or was soft-deleted).
    bool update(long long id, const Employee& input);

    // Soft delete: sets status = 0 and deleted_at = now.
    bool softDelete(long long id);

private:
    Database& db_;

    Employee mapRow(Statement& stmt);
};
