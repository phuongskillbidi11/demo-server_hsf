#include "services/OutboxService.h"

#include <algorithm>
#include <chrono>
#include <ctime>
#include <iomanip>
#include <iostream>
#include <nlohmann/json.hpp>
#include <sstream>
#include <stdexcept>
#include <vector>

#include "models/UserProfile.h"

namespace {

struct PendingMessage {
    long long id;
    std::string payload;
};

std::string nowIsoUtcWithMilliseconds() {
    const auto now = std::chrono::system_clock::now();
    const auto milliseconds =
        std::chrono::duration_cast<std::chrono::milliseconds>(now.time_since_epoch()) % 1000;
    const std::time_t value = std::chrono::system_clock::to_time_t(now);
    std::tm utc{};
#ifdef _WIN32
    gmtime_s(&utc, &value);
#else
    gmtime_r(&value, &utc);
#endif

    std::ostringstream stream;
    stream << std::put_time(&utc, "%Y-%m-%dT%H:%M:%S") << '.' << std::setfill('0')
           << std::setw(3) << milliseconds.count() << 'Z';
    return stream.str();
}

std::string toIsoUtc(std::string timestamp) {
    std::replace(timestamp.begin(), timestamp.end(), ' ', 'T');
    timestamp += 'Z';
    return timestamp;
}

}  // namespace

OutboxService::OutboxService(Database& db, AmqpPublisher& publisher)
    : db_(db), publisher_(publisher) {}

OutboxService::~OutboxService() {
    stop();
}

void OutboxService::enqueueCardIssued(long long employeeId, const std::string& cardUid) {
    // The CardService caller already owns db_.mutex(); locking it again would deadlock.
    Statement profileRow(db_.handle(), R"sql(
        SELECT e.employee_code, e.full_name, c.register_time, e.gender,
               e.role, e.contract_start, e.contract_end
        FROM employees e
        JOIN cards c ON c.employee_id = e.id
        WHERE e.id = ? AND c.card_uid = ? AND c.active = 1
        ORDER BY c.id DESC
        LIMIT 1
    )sql");
    profileRow.bind(1, employeeId);
    profileRow.bind(2, cardUid);
    if (!profileRow.step()) {
        throw std::runtime_error("cannot build card.issued profile for card_uid '" + cardUid +
                                 "'");
    }

    // Role, gender and the contract window all come off the employee row now.
    // There is no config left to disagree with it and nothing to resolve.
    UserProfile profile{profileRow.getText(1),
                        cardUid,
                        profileRow.getText(3),
                        profileRow.getText(4),
                        toIsoUtc(profileRow.getText(2)),
                        profileRow.getText(5),
                        profileRow.getText(6)};

    enqueue("card.issued", profile, nlohmann::json::object());
}

void OutboxService::enqueueCardCancelled(const UserProfile& profile, const std::string& reason) {
    enqueue("card.cancelled", profile, {{"reason", reason}});
}

void OutboxService::enqueueCardReplaced(const UserProfile& profile,
                                        const std::string& oldCardUid) {
    // card_uid in the payload is the NEW card; the one being retired is named
    // separately so a consumer can find the record it already holds.
    enqueue("card.replaced", profile, {{"old_card_uid", oldCardUid}});
}

void OutboxService::enqueue(const std::string& eventType, const UserProfile& profile,
                            const nlohmann::json& extra) {
    // Insert first to get the rowid, then fill the payload in with that id inside
    // it (D7): the message id and the outbox row are the same number, so a
    // consumer can spot a republish after a crash.
    Statement insert(db_.handle(), "INSERT INTO outbox (event_type, payload) VALUES (?, '')");
    insert.bind(1, eventType);
    insert.step();
    const long long rowId = db_.lastInsertRowId();

    nlohmann::json payload = profile.toJson();
    for (auto it = extra.begin(); it != extra.end(); ++it) {
        payload[it.key()] = it.value();
    }

    const nlohmann::json envelope{
        {"id", std::to_string(rowId)},
        {"ts", nowIsoUtcWithMilliseconds()},
        {"v", 1},
        {"src", "demo-server"},
        {"type", eventType},
        {"payload", payload},
    };

    Statement update(db_.handle(), "UPDATE outbox SET payload = ? WHERE id = ?");
    update.bind(1, envelope.dump());
    update.bind(2, rowId);
    update.step();
}

void OutboxService::start() {
    if (drainThread_.joinable()) return;
    stopping_ = false;
    drainThread_ = std::thread(&OutboxService::drainLoop, this);
}

void OutboxService::stop() {
    stopping_ = true;
    if (drainThread_.joinable()) drainThread_.join();
}

void OutboxService::drainLoop() {
    while (!stopping_) {
        std::vector<PendingMessage> pending;
        {
            std::lock_guard<std::mutex> lock(db_.mutex());
            Statement select(db_.handle(),
                             "SELECT id, payload FROM outbox WHERE sent_at IS NULL "
                             "ORDER BY id LIMIT 20");
            while (select.step()) {
                pending.push_back(PendingMessage{select.getInt64(0), select.getText(1)});
            }
        }

        if (pending.empty()) {
            std::this_thread::sleep_for(std::chrono::milliseconds(250));
            continue;
        }

        bool publishFailed = false;
        for (const PendingMessage& message : pending) {
            if (stopping_) break;
            if (!publisher_.publish(message.payload)) {
                publishFailed = true;
                break;
            }

            {
                std::lock_guard<std::mutex> lock(db_.mutex());
                Statement markSent(
                    db_.handle(),
                    "UPDATE outbox SET sent_at = datetime('now') WHERE id = ? AND sent_at IS NULL");
                markSent.bind(1, message.id);
                markSent.step();
            }
        }

        if (publishFailed) std::this_thread::sleep_for(std::chrono::seconds(1));
    }
}
