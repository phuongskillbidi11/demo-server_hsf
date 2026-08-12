#include <csignal>
#include <fstream>
#include <httplib.h>
#include <iostream>
#include <nlohmann/json.hpp>
#include <sstream>

#include "controllers/ApiKeyController.h"
#include "controllers/CardController.h"
#include "controllers/CitizenController.h"
#include "controllers/DashboardController.h"
#include "controllers/EmployeeController.h"
#include "controllers/RabbitMqController.h"
#include "controllers/RestLogController.h"
#include "controllers/UserListController.h"
#include "database/Database.h"
#include "middleware/AuthMiddleware.h"
#include "services/AmqpPublisher.h"
#include "services/ApiKeyService.h"
#include "services/CardService.h"
#include "services/EmployeeService.h"
#include "services/OutboxService.h"
#include "services/RestLogService.h"

using json = nlohmann::json;

namespace {

httplib::Server* runningServer = nullptr;

void stopServerOnSignal(int) {
    if (runningServer) runningServer->stop();
}

struct ServerConfig {
    std::string host = "0.0.0.0";
    int port = 8080;
    std::string databasePath = "database/demo.sqlite";
};

ServerConfig loadConfig(const std::string& path) {
    ServerConfig config;
    std::ifstream file(path);
    if (!file.is_open()) {
        std::cerr << "Warning: could not open " << path << ", using default config\n";
        return config;
    }
    json j;
    file >> j;
    config.host = j.value("host", config.host);
    config.port = j.value("port", config.port);
    config.databasePath = j.value("database_path", config.databasePath);
    return config;
}

// Seeds a default API-Key on first run so the Gateway Test page has
// something to authenticate with immediately after a fresh checkout.
void seedDefaultApiKeyIfEmpty(ApiKeyService& apiKeyService) {
    if (!apiKeyService.list().empty()) return;
    ApiKey key = apiKeyService.create("Gateway-Demo-01", "Auto-seeded on first run", "");
    std::cout << "==================================================\n";
    std::cout << " No API-Keys found. Seeded a default one:\n";
    std::cout << "   Gateway Name: " << key.gateway_name << "\n";
    std::cout << "   API-Key:      " << key.api_key << "\n";
    std::cout << " Manage keys at /api-keys.html\n";
    std::cout << "==================================================\n";
}

}  // namespace

int main(int argc, char** argv) {
    std::string configPath = argc > 1 ? argv[1] : "config/server.json";
    ServerConfig config = loadConfig(configPath);

    Database db(config.databasePath);
    db.initSchema();

    EmployeeService employeeService(db);
    try {
    AmqpPublisher publisher("config/rabbitmq.json");
    OutboxService outbox(db, publisher);
    CardService cardService(db, outbox);
    ApiKeyService apiKeyService(db);
    RestLogService restLogService(db);
    AuthMiddleware auth(apiKeyService);

    seedDefaultApiKeyIfEmpty(apiKeyService);

    httplib::Server server;

    server.set_mount_point("/", "./frontend");

    EmployeeController employeeController(server, employeeService, cardService);
    CitizenController citizenController(server, employeeService, auth, restLogService, apiKeyService);
    CardController cardController(server, cardService, auth, restLogService, apiKeyService);
    ApiKeyController apiKeyController(server, apiKeyService);
    DashboardController dashboardController(server, db);
    RestLogController restLogController(server, restLogService);
    RabbitMqController rabbitMqController(server, publisher, db);
    UserListController userListController(server, cardService, auth,
                                          restLogService, apiKeyService);

    server.set_error_handler([](const httplib::Request&, httplib::Response& res) {
        if (res.body.empty()) {
            json body{{"success", false}, {"code", res.status}, {"message", "Not Found"}};
            res.set_content(body.dump(), "application/json");
        }
    });

    server.set_exception_handler(
        [](const httplib::Request&, httplib::Response& res, const std::exception_ptr& ep) {
            std::string message = "Internal Server Error";
            try {
                if (ep) std::rethrow_exception(ep);
            } catch (const std::exception& e) {
                message = e.what();
            }
            json body{{"success", false}, {"code", 500}, {"message", message}};
            res.status = 500;
            res.set_content(body.dump(), "application/json");
        });

    std::cout << "Demo Card Registration Server listening on " << config.host << ":" << config.port
               << "\n";
    std::cout << "Database: " << config.databasePath << "\n";

    runningServer = &server;
    std::signal(SIGINT, stopServerOnSignal);
    outbox.start();
    const bool listened = server.listen(config.host, config.port);
    outbox.stop();
    runningServer = nullptr;

    if (!listened) {
        std::cerr << "Failed to start server on " << config.host << ":" << config.port << "\n";
        return 1;
    }

    return 0;
    } catch (const std::exception& e) {
        // Startup failure. An unhandled exception here gives a Windows crash
        // dialog and a confusing exit code; a printed reason and a non-zero
        // return is what "refused to start" should look like.
        std::cerr << "Startup failed: " << e.what() << "\n";
        return 1;
    }
}
