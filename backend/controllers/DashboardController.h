#pragma once

#include <httplib.h>

#include "../database/Database.h"

// Aggregate counters for the dashboard: total employees, total registered
// (active) cards, gateways seen recently, and today's registrations.
class DashboardController {
public:
    DashboardController(httplib::Server& server, Database& db) : db_(db) { registerRoutes(server); }

private:
    Database& db_;

    void registerRoutes(httplib::Server& server);
};
