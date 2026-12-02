#pragma once

#include "session/SessionStorage.h"

#include <chrono>
#include <condition_variable>
#include <hiredis/hiredis.h>
#include <mutex>

#include <memory>
#include <optional>
#include <string>
#include <vector>

namespace http
{
class HttpServer;
}

namespace http::redis
{
struct Config
{
    std::string host;
    unsigned short port;
    std::string username;
    std::string password;
    std::string prefix;
    unsigned poolSize = 8;
};

class Client
{
public:
    using Reply = std::unique_ptr<redisReply, decltype(&freeReplyObject)>;

    explicit Client(Config config);
    Reply command(const std::vector<std::string> &args) const;
    std::string key(const std::string &suffix) const
    {
        return config_.prefix + ":" + suffix;
    }

private:
    using Connection = std::unique_ptr<redisContext, decltype(&redisFree)>;

    Connection connect() const;
    Connection acquire() const;
    void release(Connection connection) const;

    Config config_;
    mutable std::mutex mutex_;
    mutable std::condition_variable available_;
    mutable std::vector<Connection> idle_;
    mutable unsigned allocated_ = 0;
};

class Storage final : public session::SessionStorage
{
public:
    Storage(const Client &client, std::chrono::seconds ttl);
    void save(const std::shared_ptr<session::Session> &session) override;
    std::shared_ptr<session::Session> load(const std::string &sessionId) override;
    std::shared_ptr<session::Session> renew(const std::string &sessionId) override;
    void remove(const std::string &sessionId) override;

private:
    std::shared_ptr<session::Session> parse(const std::string &id, const redisReply &result) const;
    const Client &client_;
    std::chrono::seconds ttl_;
};

bool enableRateLimit(
    HttpServer &server,
    const Client &client,
    unsigned auth,
    unsigned other,
    unsigned seconds,
    bool trustLoopbackProxy
);

// Atomically increments a sliding quota bucket; returns Retry-After seconds when exceeded, or
// nullopt if allowed.
std::optional<long long> consumeQuota(
    const Client &client, const std::string &bucket, unsigned limit, unsigned windowSeconds
);
} // namespace http::redis
