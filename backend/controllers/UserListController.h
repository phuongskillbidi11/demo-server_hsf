#pragma once

#include <httplib.h>

#include "../middleware/AuthMiddleware.h"
#include "../services/ApiKeyService.h"
#include "../services/CardService.h"
#include "../services/RestLogService.h"

class UserListController {
public:
    UserListController(httplib::Server& server, CardService& cardService,
                       AuthMiddleware& auth,
                       RestLogService& restLog, ApiKeyService& apiKeyService)
        : cardService_(cardService), auth_(auth),
          restLog_(restLog), apiKeyService_(apiKeyService) {
        registerRoutes(server);
    }

private:
    CardService& cardService_;
   AuthMiddleware& auth_;
    RestLogService& restLog_;
    ApiKeyService& apiKeyService_;

    void registerRoutes(httplib::Server& server);
};
