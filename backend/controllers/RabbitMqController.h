#pragma once

#include <httplib.h>

#include "../database/Database.h"
#include "../services/AmqpPublisher.h"

// Admin-facing view and editor for the broker connection.
//
// Not gated by API-Key, matching every other admin endpoint (AuthMiddleware.h).
// That is a deliberate choice for a development machine and a real exposure on a
// shared network: this page can rewrite where card events are sent. See the
// "Knowingly unverified" note in the plan.
class RabbitMqController {
public:
    RabbitMqController(httplib::Server& server, AmqpPublisher& publisher, Database& db)
        : publisher_(publisher), db_(db) {
        registerRoutes(server);
    }

private:
    AmqpPublisher& publisher_;
    Database& db_;

    void registerRoutes(httplib::Server& server);
};
