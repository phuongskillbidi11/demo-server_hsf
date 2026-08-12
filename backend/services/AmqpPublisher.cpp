#include "services/AmqpPublisher.h"

#ifdef _WIN32
#include <winsock2.h>
#endif

#include <rabbitmq-c/amqp.h>
#include <rabbitmq-c/tcp_socket.h>

#include <cstdlib>
#include <cstring>
#include <fstream>
#include <mutex>
#include <iostream>
#include <nlohmann/json.hpp>
#include <utility>

namespace {

constexpr int kChannel = 1;
constexpr const char* kQueue = "hsf.card.issued";

struct AmqpConfig {
    std::string host = "localhost";
    int port = 5672;
    std::string vhost = "/";
    std::string user = "dev";
    std::string password;  // never a default: a baked-in one ends up committed
    std::string exchange = "hsf.card";
    std::string routingKey = "card.issued";
};

AmqpConfig loadConfig(const std::string& path) {
    AmqpConfig config;
    std::ifstream file(path);
    if (!file.is_open()) {
        // Expected on a fresh clone: the file is deliberately untracked because
        // it carries a password. Say what to do rather than start with defaults
        // that cannot log in and fail later with a confusing "login refused".
        std::cerr << "Warning: could not open " << path << "\n"
                  << "         copy config/rabbitmq.example.json to " << path
                  << " and fill in the password,\n"
                  << "         or set RABBITMQ_USER and RABBITMQ_PASSWORD in the environment.\n";
    } else {
        nlohmann::json json;
        file >> json;
        config.host = json.value("host", config.host);
        config.port = json.value("port", config.port);
        config.vhost = json.value("vhost", config.vhost);
        config.user = json.value("user", config.user);
        config.password = json.value("password", config.password);
        config.exchange = json.value("exchange", config.exchange);
        config.routingKey = json.value("routing_key", config.routingKey);
    }

    // The environment wins over the file. config/rabbitmq.json is untracked (see
    // .gitignore) and holds the local development credential; the company
    // broker's belongs in the environment, where it is not committed, not diffed
    // and not in anybody's shell history by accident.
    if (const char* fromEnv = std::getenv("RABBITMQ_PASSWORD")) {
        config.password = fromEnv;
    }
    if (const char* fromEnv = std::getenv("RABBITMQ_USER")) {
        config.user = fromEnv;
    }

    // An empty password reaches the broker as a login refusal, which reads like
    // a wrong password rather than a missing one. Name the real cause here.
    if (config.password.empty()) {
        std::cerr << "Warning: no RabbitMQ password configured. Publishing will fail with\n"
                  << "         'login refused' until one is set in " << path
                  << " or RABBITMQ_PASSWORD.\n";
    }
    return config;
}

bool replyOk(amqp_rpc_reply_t reply, const char* operation) {
    if (reply.reply_type == AMQP_RESPONSE_NORMAL) return true;
    std::cerr << "RabbitMQ " << operation << " failed (reply_type=" << reply.reply_type << ")\n";
    return false;
}

}  // namespace

struct AmqpPublisher::Impl {
    explicit Impl(const std::string& configPath)
        : path(configPath), config(loadConfig(configPath)) {}

    ~Impl() {
        if (connection && connected) {
            amqp_channel_close(connection, kChannel, AMQP_REPLY_SUCCESS);
            amqp_connection_close(connection, AMQP_REPLY_SUCCESS);
        }
        reset();
    }

    bool publish(const std::string& body) {
        // The drain thread is the only caller today, but the admin page can now
        // reconfigure underneath it, so the lock is no longer optional.
        std::lock_guard<std::mutex> lock(mutex);
        lastError.clear();
        if (publishOnce(body) || publishOnce(body)) {
            lastOk = true;
            return true;
        }
        lastOk = false;
        if (lastError.empty()) lastError = "publish failed";
        return false;
    }

    AmqpPublisher::Settings settings() {
        std::lock_guard<std::mutex> lock(mutex);
        AmqpPublisher::Settings s;
        s.host = config.host;
        s.port = config.port;
        s.vhost = config.vhost;
        s.user = config.user;
        s.exchange = config.exchange;
        s.routingKey = config.routingKey;
        s.passwordSet = !config.password.empty();
        s.passwordFromEnvironment = std::getenv("RABBITMQ_PASSWORD") != nullptr;
        return s;
    }

    std::string applySettings(const AmqpPublisher::Settings& s, const std::string& password) {
        std::lock_guard<std::mutex> lock(mutex);
        AmqpConfig next = config;
        next.host = s.host;
        next.port = s.port;
        next.vhost = s.vhost;
        next.user = s.user;
        next.exchange = s.exchange;
        next.routingKey = s.routingKey;
        if (!password.empty()) next.password = password;

        nlohmann::json out{{"host", next.host},   {"port", next.port},
                           {"vhost", next.vhost}, {"user", next.user},
                           {"password", next.password},
                           {"exchange", next.exchange},
                           {"routing_key", next.routingKey}};
        std::ofstream file(path, std::ios::trunc);
        if (!file.is_open()) return "cannot write " + path;
        file << out.dump(2) << "\n";
        if (!file.good()) return "failed writing " + path;

        config = next;
        // Drop the connection rather than mutate it: reconnecting with the new
        // values is the only way the change actually takes effect.
        reset();
        lastError.clear();
        return "";
    }

    std::string testConnection() {
        std::lock_guard<std::mutex> lock(mutex);
        reset();
        lastError.clear();
        if (!connect()) {
            return lastError.empty() ? "connection failed" : lastError;
        }
        reset();  // a test must not leave a connection behind
        return "";
    }

    bool ok() const { return lastOk; }
    std::string error() const { return lastError; }

private:
    bool connect() {
        if (connected) return true;
        reset();

        connection = amqp_new_connection();
        socket = amqp_tcp_socket_new(connection);
        if (!socket) {
            lastError = "socket creation failed";
            std::cerr << "RabbitMQ " << lastError << "\n";
            reset();
            return false;
        }

        const int socketStatus = amqp_socket_open(socket, config.host.c_str(), config.port);
        if (socketStatus != AMQP_STATUS_OK) {
            lastError = "cannot reach " + config.host + ":" + std::to_string(config.port) +
                        " (status " + std::to_string(socketStatus) + ")";
            std::cerr << "RabbitMQ " << lastError << "\n";
            reset();
            return false;
        }

        if (!replyOk(amqp_login(connection, config.vhost.c_str(), 0, 131072, 0,
                                AMQP_SASL_METHOD_PLAIN, config.user.c_str(),
                                config.password.c_str()),
                     "login")) {
            // The broker refuses a bad password and a missing vhost the same way,
            // so name both rather than guess which one it was.
            lastError = "login refused for user '" + config.user + "' on vhost '" + config.vhost +
                        "' -- wrong password, or the vhost does not exist or is not permitted";
            reset();
            return false;
        }

        amqp_channel_open(connection, kChannel);
        if (!replyOk(amqp_get_rpc_reply(connection), "channel_open")) {
            reset();
            return false;
        }

        amqp_exchange_declare(connection, kChannel, amqp_cstring_bytes(config.exchange.c_str()),
                              amqp_cstring_bytes("direct"), 0, 1, 0, 0, amqp_empty_table);
        if (!replyOk(amqp_get_rpc_reply(connection), "exchange_declare")) {
            reset();
            return false;
        }

        amqp_queue_declare(connection, kChannel, amqp_cstring_bytes(kQueue), 0, 1, 0, 0,
                           amqp_empty_table);
        if (!replyOk(amqp_get_rpc_reply(connection), "queue_declare")) {
            reset();
            return false;
        }

        amqp_queue_bind(connection, kChannel, amqp_cstring_bytes(kQueue),
                        amqp_cstring_bytes(config.exchange.c_str()),
                        amqp_cstring_bytes(config.routingKey.c_str()), amqp_empty_table);
        if (!replyOk(amqp_get_rpc_reply(connection), "queue_bind")) {
            reset();
            return false;
        }

        amqp_confirm_select(connection, kChannel);
        if (!replyOk(amqp_get_rpc_reply(connection), "confirm_select")) {
            reset();
            return false;
        }

        connected = true;
        return true;
    }

    bool publishOnce(const std::string& body) {
        if (!connect()) return false;

        amqp_basic_properties_t properties;
        std::memset(&properties, 0, sizeof(properties));
        properties._flags = AMQP_BASIC_CONTENT_TYPE_FLAG | AMQP_BASIC_DELIVERY_MODE_FLAG;
        properties.content_type = amqp_cstring_bytes("application/json");
        properties.delivery_mode = 2;

        const int status = amqp_basic_publish(
            connection, kChannel, amqp_cstring_bytes(config.exchange.c_str()),
            amqp_cstring_bytes(config.routingKey.c_str()), 0, 0, &properties,
            amqp_bytes_t{body.size(), const_cast<char*>(body.data())});
        if (status != AMQP_STATUS_OK) {
            std::cerr << "RabbitMQ publish failed (status=" << status << ")\n";
            reset();
            return false;
        }

        amqp_frame_t frame;
        timeval timeout{5, 0};
        const int confirmStatus = amqp_simple_wait_frame_noblock(connection, &frame, &timeout);
        if (confirmStatus != AMQP_STATUS_OK || frame.frame_type != AMQP_FRAME_METHOD ||
            frame.payload.method.id != AMQP_BASIC_ACK_METHOD) {
            std::cerr << "RabbitMQ publisher confirm failed (status=" << confirmStatus << ")\n";
            reset();
            return false;
        }

        return true;
    }

    void reset() {
        if (connection) amqp_destroy_connection(connection);
        connection = nullptr;
        socket = nullptr;
        connected = false;
    }

    std::string path;
    std::mutex mutex;
    std::string lastError;
    bool lastOk = true;
    AmqpConfig config;
    amqp_connection_state_t connection = nullptr;
    amqp_socket_t* socket = nullptr;
    bool connected = false;
};

AmqpPublisher::AmqpPublisher(const std::string& configPath)
    : impl_(std::make_unique<Impl>(configPath)) {}

AmqpPublisher::~AmqpPublisher() = default;

bool AmqpPublisher::publish(const std::string& body) {
    return impl_->publish(body);
}

AmqpPublisher::Settings AmqpPublisher::settings() const {
    return impl_->settings();
}

std::string AmqpPublisher::applySettings(const Settings& settings, const std::string& password) {
    return impl_->applySettings(settings, password);
}

std::string AmqpPublisher::testConnection() {
    return impl_->testConnection();
}

bool AmqpPublisher::lastPublishOk() const {
    return impl_->ok();
}

std::string AmqpPublisher::lastError() const {
    return impl_->error();
}
