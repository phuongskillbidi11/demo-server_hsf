#pragma once

#include <atomic>
#include <string>
#include <thread>

#include "database/Database.h"
#include "services/AmqpPublisher.h"
#include "services/UserProfileSource.h"

class OutboxService {
public:
    OutboxService(Database& db, UserProfileSource& profileSource, AmqpPublisher& publisher);
    ~OutboxService();

    void enqueueCardIssued(long long employeeId, const std::string& cardUid);
    void start();
    void stop();

private:
    void drainLoop();

    Database& db_;
    UserProfileSource& profileSource_;
    AmqpPublisher& publisher_;
    std::atomic<bool> stopping_{false};
    std::thread drainThread_;
};
