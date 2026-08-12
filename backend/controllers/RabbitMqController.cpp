#include "RabbitMqController.h"

#include <nlohmann/json.hpp>
#include <string>

#include "../database/Statement.h"
#include "../utils/JsonResponse.h"

using json = nlohmann::json;

void RabbitMqController::registerRoutes(httplib::Server& server) {
    server.Get("/api/rabbitmq/config", [this](const httplib::Request&, httplib::Response& res) {
        const auto s = publisher_.settings();
        // The password is never sent back. password_set says only whether one
        // exists, so the page can show "unchanged" instead of an empty box that
        // looks like the credential was lost.
        JsonResponse::ok(res, json{{"host", s.host},
                                    {"port", s.port},
                                    {"vhost", s.vhost},
                                    {"user", s.user},
                                    {"exchange", s.exchange},
                                    {"routing_key", s.routingKey},
                                    {"password_set", s.passwordSet},
                                    {"password_from_environment", s.passwordFromEnvironment}});
    });

    server.Put("/api/rabbitmq/config", [this](const httplib::Request& req, httplib::Response& res) {
        json body;
        try {
            body = json::parse(req.body);
        } catch (const std::exception&) {
            JsonResponse::error(res, 400, "Invalid JSON body");
            return;
        }

        AmqpPublisher::Settings s;
        s.host = body.value("host", "");
        s.port = body.value("port", 5672);
        s.vhost = body.value("vhost", "/");
        s.user = body.value("user", "");
        s.exchange = body.value("exchange", "");
        s.routingKey = body.value("routing_key", "");
        const std::string password = body.value("password", "");

        if (s.host.empty() || s.user.empty() || s.exchange.empty() || s.routingKey.empty()) {
            JsonResponse::error(res, 400, "host, user, exchange and routing_key are required");
            return;
        }
        if (s.port <= 0 || s.port > 65535) {
            JsonResponse::error(res, 400, "port must be between 1 and 65535");
            return;
        }

        const std::string error = publisher_.applySettings(s, password);
        if (!error.empty()) {
            JsonResponse::error(res, 500, error);
            return;
        }
        JsonResponse::ok(res, json::object(), "Saved. The next publish uses the new settings.");
    });

    server.Post("/api/rabbitmq/test", [this](const httplib::Request&, httplib::Response& res) {
        const std::string error = publisher_.testConnection();
        if (!error.empty()) {
            JsonResponse::error(res, 502, error);
            return;
        }
        JsonResponse::ok(res, json::object(), "Connected and logged in.");
    });

    // What the outbox looks like right now. This is the honest answer to "is it
    // working" -- a pending count that keeps climbing means the broker is
    // unreachable, whatever the config page claims.
    server.Get("/api/rabbitmq/status", [this](const httplib::Request&, httplib::Response& res) {
        long long pending = 0;
        long long sent = 0;
        std::string oldestPending;
        {
            std::lock_guard<std::mutex> lock(db_.mutex());
            Statement stmt(db_.handle(),
                           "SELECT COUNT(*), "
                           "SUM(CASE WHEN sent_at IS NULL THEN 1 ELSE 0 END), "
                           "MIN(CASE WHEN sent_at IS NULL THEN created_at END) FROM outbox");
            if (stmt.step()) {
                sent = stmt.getInt64(0);
                pending = stmt.getInt64(1);
                if (!stmt.isNull(2)) oldestPending = stmt.getText(2);
            }
        }

        JsonResponse::ok(res, json{{"total_events", sent},
                                    {"pending", pending},
                                    {"sent", sent - pending},
                                    {"oldest_pending", oldestPending},
                                    {"last_publish_ok", publisher_.lastPublishOk()},
                                    {"last_error", publisher_.lastError()}});
    });

    server.Get("/api/rabbitmq/events", [this](const httplib::Request& req, httplib::Response& res) {
        int limit = 20;
        if (req.has_param("limit")) {
            try {
                limit = std::stoi(req.get_param_value("limit"));
            } catch (const std::exception&) {
            }
        }
        if (limit < 1 || limit > 200) limit = 20;

        json arr = json::array();
        {
            std::lock_guard<std::mutex> lock(db_.mutex());
            Statement stmt(db_.handle(),
                           "SELECT id, event_type, created_at, sent_at, payload "
                           "FROM outbox ORDER BY id DESC LIMIT ?");
            stmt.bind(1, limit);
            while (stmt.step()) {
                arr.push_back(json{{"id", stmt.getInt64(0)},
                                    {"event_type", stmt.getText(1)},
                                    {"created_at", stmt.getText(2)},
                                    {"sent_at", stmt.isNull(3) ? "" : stmt.getText(3)},
                                    {"payload", stmt.getText(4)}});
            }
        }
        JsonResponse::ok(res, arr);
    });
}
