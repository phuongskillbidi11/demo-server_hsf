#pragma once

#include <httplib.h>
#include <nlohmann/json.hpp>

#include "../models/Employee.h"

#include "../services/CardService.h"
#include "../services/EmployeeService.h"

class EmployeeController {
public:
    EmployeeController(httplib::Server& server, EmployeeService& employeeService,
                        CardService& cardService)
        : employeeService_(employeeService), cardService_(cardService) {
        registerRoutes(server);
    }

private:
    EmployeeService& employeeService_;
    CardService& cardService_;

    void registerRoutes(httplib::Server& server);
};
