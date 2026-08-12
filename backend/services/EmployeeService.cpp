#include "EmployeeService.h"

#include <algorithm>
#include <cctype>
#include <stdexcept>

#include "../utils/Time.h"

namespace {

std::string toLower(std::string s) {
    std::transform(s.begin(), s.end(), s.begin(), [](unsigned char c) { return std::tolower(c); });
    return s;
}

// Whitelist sort column to avoid building SQL from unsanitized input.
std::string sanitizeSortColumn(const std::string& col) {
    static const std::vector<std::string> allowed = {
        "id", "employee_code", "full_name", "citizen_id", "department", "status", "created_at"};
    if (std::find(allowed.begin(), allowed.end(), col) != allowed.end()) return col;
    return "id";
}

std::string sanitizeSortDir(const std::string& dir) {
    return toLower(dir) == "desc" ? "DESC" : "ASC";
}

const char* kSelectColumns =
    "e.id, e.employee_code, e.full_name, e.citizen_id, e.birthday, e.department, "
    "e.position, e.phone, e.status, e.created_at, e.updated_at, "
    "c.card_uid, c.active, c.register_time, e.gender, "
    "e.role, e.contract_start, e.contract_end";

const char* kJoin = "LEFT JOIN cards c ON c.employee_id = e.id AND c.active = 1";

}  // namespace

Employee EmployeeService::mapRow(Statement& stmt) {
    Employee e;
    e.id = stmt.getInt64(0);
    e.employee_code = stmt.getText(1);
    e.full_name = stmt.getText(2);
    e.citizen_id = stmt.getText(3);
    e.birthday = stmt.getText(4);
    e.department = stmt.getText(5);
    e.position = stmt.getText(6);
    e.phone = stmt.getText(7);
    e.status = stmt.getInt(8);
    e.created_at = stmt.getText(9);
    e.updated_at = stmt.getText(10);
    if (!stmt.isNull(11)) {
        e.card_uid = stmt.getText(11);
        e.card_status = stmt.getInt(12) ? "ACTIVE" : "INACTIVE";
        e.registration_time = stmt.getText(13);
    }
    // Appended at 14 rather than inserted next to the other employee columns, so
    // the card indices 11-13 above keep their meaning.
    e.gender = stmt.getText(14);
    e.role = stmt.getText(15);
    e.contract_start = stmt.getText(16);
    e.contract_end = stmt.getText(17);
    return e;
}

std::vector<Employee> EmployeeService::list(const EmployeeListOptions& opts) {
    std::lock_guard<std::mutex> lock(db_.mutex());

    std::string sql = std::string("SELECT ") + kSelectColumns + " FROM employees e " + kJoin +
                       " WHERE e.deleted_at IS NULL";

    if (!opts.search.empty()) {
        sql += " AND (e.full_name LIKE ? OR e.employee_code LIKE ? OR e.citizen_id LIKE ?)";
    }
    if (!opts.department.empty()) {
        sql += " AND e.department = ?";
    }
    if (!opts.status.empty()) {
        sql += " AND e.status = ?";
    }
    sql += " ORDER BY e." + sanitizeSortColumn(opts.sortBy) + " " + sanitizeSortDir(opts.sortDir);

    Statement stmt(db_.handle(), sql);
    int idx = 1;
    if (!opts.search.empty()) {
        std::string pattern = "%" + opts.search + "%";
        stmt.bind(idx++, pattern);
        stmt.bind(idx++, pattern);
        stmt.bind(idx++, pattern);
    }
    if (!opts.department.empty()) {
        stmt.bind(idx++, opts.department);
    }
    if (!opts.status.empty()) {
        stmt.bind(idx++, std::stoi(opts.status));
    }

    std::vector<Employee> results;
    while (stmt.step()) {
        results.push_back(mapRow(stmt));
    }
    return results;
}

std::optional<Employee> EmployeeService::getById(long long id) {
    std::lock_guard<std::mutex> lock(db_.mutex());
    std::string sql = std::string("SELECT ") + kSelectColumns + " FROM employees e " + kJoin +
                       " WHERE e.id = ? AND e.deleted_at IS NULL";
    Statement stmt(db_.handle(), sql);
    stmt.bind(1, id);
    if (!stmt.step()) return std::nullopt;
    return mapRow(stmt);
}

std::optional<Employee> EmployeeService::getByCode(const std::string& employeeCode) {
    std::lock_guard<std::mutex> lock(db_.mutex());
    std::string sql = std::string("SELECT ") + kSelectColumns + " FROM employees e " + kJoin +
                       " WHERE e.employee_code = ? AND e.deleted_at IS NULL";
    Statement stmt(db_.handle(), sql);
    stmt.bind(1, employeeCode);
    if (!stmt.step()) return std::nullopt;
    return mapRow(stmt);
}

std::optional<Employee> EmployeeService::getByCitizenId(const std::string& citizenId) {
    std::lock_guard<std::mutex> lock(db_.mutex());
    std::string sql = std::string("SELECT ") + kSelectColumns + " FROM employees e " + kJoin +
                       " WHERE e.citizen_id = ? AND e.deleted_at IS NULL";
    Statement stmt(db_.handle(), sql);
    stmt.bind(1, citizenId);
    if (!stmt.step()) return std::nullopt;
    return mapRow(stmt);
}

Employee EmployeeService::create(const Employee& input) {
    std::lock_guard<std::mutex> lock(db_.mutex());

    {
        Statement check(db_.handle(),
                        "SELECT id FROM employees WHERE employee_code = ? AND deleted_at IS NULL");
        check.bind(1, input.employee_code);
        if (check.step()) {
            throw std::runtime_error("DUPLICATE_CODE");
        }
    }

    std::string now = utils::nowTimestamp();
    Statement stmt(db_.handle(), R"sql(
        INSERT INTO employees (employee_code, full_name, citizen_id, birthday, department,
                                position, phone, gender, role, contract_start, contract_end,
                                status, created_at, updated_at)
        VALUES (?, ?, ?, ?, ?, ?, ?, ?, ?, ?, ?, ?, ?, ?)
    )sql");
    stmt.bind(1, input.employee_code);
    stmt.bind(2, input.full_name);
    stmt.bind(3, input.citizen_id);
    stmt.bind(4, input.birthday);
    stmt.bind(5, input.department);
    stmt.bind(6, input.position);
    stmt.bind(7, input.phone);
    stmt.bind(8, input.gender);
    stmt.bind(9, input.role);
    stmt.bind(10, input.contract_start);
    stmt.bind(11, input.contract_end);
    stmt.bind(12, input.status);
    stmt.bind(13, now);
    stmt.bind(14, now);
    stmt.step();

    Employee created = input;
    created.id = db_.lastInsertRowId();
    created.created_at = now;
    created.updated_at = now;
    return created;
}

bool EmployeeService::update(long long id, const Employee& input) {
    std::lock_guard<std::mutex> lock(db_.mutex());

    std::string now = utils::nowTimestamp();
    Statement stmt(db_.handle(), R"sql(
        UPDATE employees
        SET full_name = ?, citizen_id = ?, birthday = ?, department = ?,
            position = ?, phone = ?, gender = ?, role = ?, contract_start = ?,
            contract_end = ?, status = ?, updated_at = ?
        WHERE id = ? AND deleted_at IS NULL
    )sql");
    stmt.bind(1, input.full_name);
    stmt.bind(2, input.citizen_id);
    stmt.bind(3, input.birthday);
    stmt.bind(4, input.department);
    stmt.bind(5, input.position);
    stmt.bind(6, input.phone);
    stmt.bind(7, input.gender);
    stmt.bind(8, input.role);
    stmt.bind(9, input.contract_start);
    stmt.bind(10, input.contract_end);
    stmt.bind(11, input.status);
    stmt.bind(12, now);
    stmt.bind(13, id);
    stmt.step();

    return sqlite3_changes(db_.handle()) > 0;
}

bool EmployeeService::softDelete(long long id) {
    std::lock_guard<std::mutex> lock(db_.mutex());

    std::string now = utils::nowTimestamp();
    Statement stmt(db_.handle(),
                    "UPDATE employees SET deleted_at = ?, status = 0, updated_at = ? "
                    "WHERE id = ? AND deleted_at IS NULL");
    stmt.bind(1, now);
    stmt.bind(2, now);
    stmt.bind(3, id);
    stmt.step();

    return sqlite3_changes(db_.handle()) > 0;
}
