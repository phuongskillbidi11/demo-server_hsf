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

    // PRECONDITION: the caller already holds db_.mutex() and is inside a
    // Transaction. This does NOT take the lock -- taking it again deadlocks the
    // server on the first card issued. Called from CardService::registerCard.
    // Writes to the database only; never touches a socket.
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
