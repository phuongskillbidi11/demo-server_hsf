#pragma once

#include <memory>
#include <string>

class AmqpPublisher {
public:
    explicit AmqpPublisher(const std::string& configPath);
    ~AmqpPublisher();

    AmqpPublisher(const AmqpPublisher&) = delete;
    AmqpPublisher& operator=(const AmqpPublisher&) = delete;

    bool publish(const std::string& body);

private:
    struct Impl;
    std::unique_ptr<Impl> impl_;
};
