#pragma once

#include <atomic>
#include <string>
#include <thread>

#include <nlohmann/json.hpp>

#include "database/Database.h"
#include "models/UserProfile.h"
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

    // Same precondition as above: caller holds the lock and is inside a
    // Transaction. Takes the profile already in hand rather than re-reading it,
    // because both callers are about to delete or deactivate the very row a
    // lookup would need -- and getting that order wrong publishes nothing while
    // returning success.
    void enqueueCardCancelled(const UserProfile& profile, const std::string& reason);
    void enqueueCardReplaced(const UserProfile& profile, const std::string& oldCardUid);

    void start();
    void stop();

private:
    void enqueue(const std::string& eventType, const UserProfile& profile,
                 const nlohmann::json& extra);
    void drainLoop();

    Database& db_;
    AmqpPublisher& publisher_;
    std::atomic<bool> stopping_{false};
    std::thread drainThread_;
};
