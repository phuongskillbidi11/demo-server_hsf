#pragma once

#include <memory>
#include <string>

class AmqpPublisher {
public:
    // What the admin page is allowed to see and change. The password is never
    // read back out -- passwordSet says only whether one exists.
    struct Settings {
        std::string host;
        int port = 5672;
        std::string vhost;
        std::string user;
        std::string exchange;
        std::string routingKey;
        bool passwordSet = false;
        bool passwordFromEnvironment = false;
    };

    explicit AmqpPublisher(const std::string& configPath);
    ~AmqpPublisher();

    AmqpPublisher(const AmqpPublisher&) = delete;
    AmqpPublisher& operator=(const AmqpPublisher&) = delete;

    bool publish(const std::string& body);

    Settings settings() const;

    // Writes the config file and drops the current connection so the next publish
    // reconnects with the new values. An empty password leaves the stored one
    // alone, so saving the form without retyping it does not wipe the credential.
    // Returns an error message, or empty on success.
    std::string applySettings(const Settings& settings, const std::string& password);

    // Opens a connection with the current settings and closes it again, without
    // publishing. Returns an empty string when it worked.
    std::string testConnection();

    // Whether the last publish attempt succeeded, and why it did not.
    bool lastPublishOk() const;
    std::string lastError() const;

private:
    struct Impl;
    std::unique_ptr<Impl> impl_;
};
