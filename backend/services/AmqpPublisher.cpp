#include "services/AmqpPublisher.h"

#ifdef _WIN32
#include <winsock2.h>
#endif

#include <rabbitmq-c/amqp.h>
#include <rabbitmq-c/tcp_socket.h>

#include <cstdlib>
#include <cstring>
#include <fstream>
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
    std::string password = "REDACTED";
    std::string exchange = "hsf.card";
    std::string routingKey = "card.issued";
};

AmqpConfig loadConfig(const std::string& path) {
    AmqpConfig config;
    std::ifstream file(path);
    if (!file.is_open()) {
        std::cerr << "Warning: could not open " << path << ", using default RabbitMQ config\n";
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

    // The environment wins over the file, so a real broker password never has to
    // be written into a tracked config. config/rabbitmq.json holds a local
    // development credential; the company broker's belongs in the environment,
    // where it is not committed, not diffed and not in anybody's shell history
    // by accident.
    if (const char* fromEnv = std::getenv("RABBITMQ_PASSWORD")) {
        config.password = fromEnv;
    }
    if (const char* fromEnv = std::getenv("RABBITMQ_USER")) {
        config.user = fromEnv;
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
    explicit Impl(const std::string& configPath) : config(loadConfig(configPath)) {}

    ~Impl() {
        if (connection && connected) {
            amqp_channel_close(connection, kChannel, AMQP_REPLY_SUCCESS);
            amqp_connection_close(connection, AMQP_REPLY_SUCCESS);
        }
        reset();
    }

    bool publish(const std::string& body) {
        if (publishOnce(body)) return true;
        return publishOnce(body);
    }

private:
    bool connect() {
        if (connected) return true;
        reset();

        connection = amqp_new_connection();
        socket = amqp_tcp_socket_new(connection);
        if (!socket) {
            std::cerr << "RabbitMQ socket creation failed\n";
            reset();
            return false;
        }

        const int socketStatus = amqp_socket_open(socket, config.host.c_str(), config.port);
        if (socketStatus != AMQP_STATUS_OK) {
            std::cerr << "RabbitMQ socket open failed for " << config.host << ':' << config.port
                      << " (status=" << socketStatus << ")\n";
            reset();
            return false;
        }

        if (!replyOk(amqp_login(connection, config.vhost.c_str(), 0, 131072, 0,
                                AMQP_SASL_METHOD_PLAIN, config.user.c_str(),
                                config.password.c_str()),
                     "login")) {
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
