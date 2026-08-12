#include "services/UserProfileSource.h"

#include <cctype>
#include <fstream>
#include <nlohmann/json.hpp>
#include <stdexcept>
#include <utility>

namespace {

bool isIsoDate(const std::string& value) {
    if (value.size() != 10 || value[4] != '-' || value[7] != '-') return false;
    for (std::size_t i = 0; i < value.size(); ++i) {
        if (i != 4 && i != 7 && !std::isdigit(static_cast<unsigned char>(value[i]))) {
            return false;
        }
    }

    const int year = std::stoi(value.substr(0, 4));
    const int month = std::stoi(value.substr(5, 2));
    const int day = std::stoi(value.substr(8, 2));
    if (year == 0 || month < 1 || month > 12 || day < 1) return false;

    static const int daysPerMonth[] = {31, 28, 31, 30, 31, 30, 31, 31, 30, 31, 30, 31};
    int maxDay = daysPerMonth[month - 1];
    const bool leapYear = (year % 4 == 0 && year % 100 != 0) || year % 400 == 0;
    if (month == 2 && leapYear) maxDay = 29;
    return day <= maxDay;
}

void requireDate(const std::string& field,
                 const std::string& value,
                 const std::string& employeeCode) {
    if (value.empty()) {
        throw std::runtime_error("missing " + field + " for employee_code '" + employeeCode + "'");
    }
    if (!isIsoDate(value)) {
        throw std::runtime_error("invalid " + field + " '" + value +
                                 "' for employee_code '" + employeeCode + "'");
    }
}

}  // namespace

UserProfileSource::UserProfileSource(const std::string& path) {
    std::ifstream file(path);
    if (!file.is_open()) {
        throw std::runtime_error("could not open '" + path + "'");
    }

    nlohmann::json config;
    file >> config;
    defaultRole_ = config.value("default_role", "employee");

    for (const auto& contractor : config.value("contractors", nlohmann::json::array())) {
        const std::string employeeCode = contractor.value("employee_code", "<missing>");
        const std::string startDate = contractor.value("start_date", "");
        const std::string expiryDate = contractor.value("expiry_date", "");

        requireDate("start_date", startDate, employeeCode);
        requireDate("expiry_date", expiryDate, employeeCode);
        if (startDate > expiryDate) {
            throw std::runtime_error("start_date '" + startDate + "' is after expiry_date '" +
                                     expiryDate + "' for employee_code '" + employeeCode + "'");
        }

        Profile profile{"contractor", startDate, expiryDate};
        if (!contractors_.emplace(employeeCode, std::move(profile)).second) {
            throw std::runtime_error("duplicate employee_code '" + employeeCode + "'");
        }
    }
}

UserProfileSource::Profile UserProfileSource::resolve(const std::string& employeeCode) const {
    const auto it = contractors_.find(employeeCode);
    if (it != contractors_.end()) return it->second;
    return Profile{defaultRole_, "", ""};
}
