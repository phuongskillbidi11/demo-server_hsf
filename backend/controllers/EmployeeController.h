#pragma once

#include <httplib.h>
#include <nlohmann/json.hpp>

#include "../models/Employee.h"

#include "../services/CardService.h"
#include "../services/EmployeeService.h"
#include "../services/UserProfileSource.h"

class EmployeeController {
public:
    EmployeeController(httplib::Server& server, EmployeeService& employeeService,
                        CardService& cardService, UserProfileSource& profileSource)
        : employeeService_(employeeService),
          cardService_(cardService),
          profileSource_(profileSource) {
        registerRoutes(server);
    }

private:
    EmployeeService& employeeService_;
    CardService& cardService_;
    // Role is not a column on employees -- it is resolved from config by
    // employee_code. The admin UI still has to show it, otherwise a contractor is
    // indistinguishable from an employee on screen and the only hint is whatever
    // someone happened to type into Department.
    UserProfileSource& profileSource_;

    nlohmann::json withRole(const Employee& employee) const;
    void registerRoutes(httplib::Server& server);
};
