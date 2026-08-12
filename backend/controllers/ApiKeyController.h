#pragma once

#include <httplib.h>

#include "../services/ApiKeyService.h"

class ApiKeyController {
public:
    ApiKeyController(httplib::Server& server, ApiKeyService& apiKeyService)
        : apiKeyService_(apiKeyService) {
        registerRoutes(server);
    }

private:
    ApiKeyService& apiKeyService_;

    void registerRoutes(httplib::Server& server);
};
