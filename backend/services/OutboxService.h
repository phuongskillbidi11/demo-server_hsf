#pragma once

#include <atomic>
#include <string>
#include <thread>

#include "database/Database.h"
#include "services/AmqpPublisher.h"

class OutboxService {
public:
    OutboxService(Database& db, AmqpPublisher& publisher);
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
    AmqpPublisher& publisher_;
    std::atomic<bool> stopping_{false};
    std::thread drainThread_;
};
