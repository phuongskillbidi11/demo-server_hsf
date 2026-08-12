#pragma once

#include <httplib.h>

#include "../middleware/AuthMiddleware.h"
#include "../services/ApiKeyService.h"
#include "../services/EmployeeService.h"
#include "../services/RestLogService.h"

class CitizenController {
public:
    CitizenController(httplib::Server& server, EmployeeService& employeeService,
                       AuthMiddleware& auth, RestLogService& restLog, ApiKeyService& apiKeyService)
        : employeeService_(employeeService), auth_(auth), restLog_(restLog),
          apiKeyService_(apiKeyService) {
        registerRoutes(server);
    }

private:
    EmployeeService& employeeService_;
    AuthMiddleware& auth_;
    RestLogService& restLog_;
    ApiKeyService& apiKeyService_;

    void registerRoutes(httplib::Server& server);
};
