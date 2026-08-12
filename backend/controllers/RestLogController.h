#pragma once

#include <httplib.h>

#include "../services/RestLogService.h"

class RestLogController {
public:
    RestLogController(httplib::Server& server, RestLogService& restLog) : restLog_(restLog) {
        registerRoutes(server);
    }

private:
    RestLogService& restLog_;

    void registerRoutes(httplib::Server& server);
};
