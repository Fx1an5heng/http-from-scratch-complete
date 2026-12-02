#include "Redis.h"
#include "app/Api.h"

#include <arpa/inet.h>

#include <algorithm>
#include <cstring>
#include <string_view>

namespace http::redis
{
namespace
{
app::ApiError unavailable()
{
    return {HttpResponse::k503ServiceUnavailable, "Redis temporarily unavailable"};
}

Client::Reply execute(redisContext *connection, const std::vector<std::string> &args)
{
    std::vector<const char *> tokens;
    std::vector<std::size_t> sizes;
    tokens.reserve(args.size());
    sizes.reserve(args.size());
    for (const auto &word : args)
    {
        tokens.push_back(word.data());
        sizes.push_back(word.size());
    }
    Client::Reply reply(
        static_cast<redisReply *>(redisCommandArgv(
            connection, static_cast<int>(tokens.size()), tokens.data(), sizes.data()
        )),
        freeReplyObject
    );
    if (!reply || reply->type == REDIS_REPLY_ERROR)
    {
        throw unavailable();
    }
    return reply;
}

class RateLimit final : public middleware::Middleware
{
public:
    RateLimit(
        const Client &client,
        unsigned auth,
        unsigned other,
        unsigned seconds,
        bool trustLoopbackProxy
    )
        : client_(client),
          auth_(auth),
          other_(other),
          seconds_(std::to_string(seconds)),
          trustLoopbackProxy_(trustLoopbackProxy)
    {
        if (!auth || !other || !seconds)
        {
            throw std::invalid_argument("Rate limits must be positive");
        }
    }

    bool before(HttpRequest &req, HttpResponse &resp) override
    {
        if (req.path().compare(0, 5, "/api/") != 0)
        {
            return true;
        }
        const bool auth = req.path() == "/api/login" || req.path() == "/api/register";
        const unsigned limit = auth ? auth_ : other_;
        const auto key =
            client_.key(std::string(auth ? "rate:auth:" : "rate:api:") + remoteAddress(req));
        // Schedule expiration and increment together, including the remaining window for
        // Retry-After.
        constexpr auto script =
            "local n=redis.call('INCR',KEYS[1]); "
            "if n==1 or redis.call('TTL',KEYS[1])<0 then redis.call('EXPIRE',KEYS[1],ARGV[1]) end; "
            "return {n,redis.call('TTL',KEYS[1])}";
        try
        {
            const auto verdict = client_.command({"EVAL", script, "1", key, seconds_});
            if (verdict->type != REDIS_REPLY_ARRAY || verdict->elements != 2 ||
                verdict->element[0]->type != REDIS_REPLY_INTEGER ||
                verdict->element[1]->type != REDIS_REPLY_INTEGER)
            {
                throw unavailable();
            }
            if (verdict->element[0]->integer <= limit)
            {
                return true;
            }
            resp.addHeader(
                "Retry-After", std::to_string(std::max(1LL, verdict->element[1]->integer))
            );
            app::reply(resp, HttpResponse::k429TooManyRequests, {{"error", "Rate limit exceeded"}});
        }
        catch (const app::ApiError &error)
        {
            app::reply(resp, error.status(), {{"error", error.what()}});
        }
        return false;
    }

    void after(const HttpRequest &, HttpResponse &) override
    {
    }

private:
    std::string remoteAddress(const HttpRequest &request) const
    {
        auto peer = request.peerAddress();
        if (!trustLoopbackProxy_ || (peer != "127.0.0.1" && peer != "::1"))
        {
            return peer;
        }
        const auto candidate = request.getHeader("X-Real-IP");
        in6_addr address{};
        char normalized[INET6_ADDRSTRLEN]{};
        for (int family : {AF_INET, AF_INET6})
        {
            if (inet_pton(family, candidate.c_str(), &address) == 1 &&
                inet_ntop(family, &address, normalized, sizeof normalized))
            {
                return normalized;
            }
        }
        return peer;
    }

    const Client &client_;
    unsigned auth_;
    unsigned other_;
    std::string seconds_;
    bool trustLoopbackProxy_;
};
} // namespace

Client::Client(Config config) : config_(std::move(config))
{
    if (config_.host.empty() || config_.port == 0 || config_.prefix.empty() ||
        config_.prefix.size() > 80 || !config_.poolSize || config_.poolSize > 64 ||
        (!config_.username.empty() && config_.password.empty()))
    {
        throw std::invalid_argument("Invalid Redis configuration");
    }
    idle_.reserve(config_.poolSize);
}

Client::Connection Client::connect() const
{
    const timeval timeout{0, 400000};
    Connection connection(
        redisConnectWithTimeout(config_.host.c_str(), config_.port, timeout), redisFree
    );
    if (!connection || connection->err || redisSetTimeout(connection.get(), timeout) != REDIS_OK)
    {
        throw unavailable();
    }
    if (!config_.password.empty())
    {
        if (config_.username.empty())
        {
            execute(connection.get(), {"AUTH", config_.password});
        }
        else
        {
            execute(connection.get(), {"AUTH", config_.username, config_.password});
        }
    }
    return connection;
}

Client::Connection Client::acquire() const
{
    {
        std::unique_lock<std::mutex> lock(mutex_);
        if (!available_.wait_for(
                lock,
                std::chrono::milliseconds(400),
                [this] { return !idle_.empty() || allocated_ < config_.poolSize; }
            ))
        {
            throw unavailable();
        }
        if (!idle_.empty())
        {
            auto connection = std::move(idle_.back());
            idle_.pop_back();
            return connection;
        }
        ++allocated_;
    }
    try
    {
        return connect();
    }
    catch (...)
    {
        release(Connection(nullptr, redisFree));
        throw;
    }
}

void Client::release(Connection connection) const
{
    {
        std::lock_guard<std::mutex> lock(mutex_);
        if (connection && !connection->err)
        {
            idle_.push_back(std::move(connection));
        }
        else
        {
            --allocated_;
        }
    }
    available_.notify_one();
}

Client::Reply Client::command(const std::vector<std::string> &args) const
{
    auto connection = acquire();
    try
    {
        auto reply = execute(connection.get(), args);
        release(std::move(connection));
        return reply;
    }
    catch (...)
    {
        // A lost reply does not prove that Redis did not apply a write.
        release(std::move(connection));
        throw;
    }
}

Storage::Storage(const Client &client, std::chrono::seconds ttl) : client_(client), ttl_(ttl)
{
}

void Storage::save(const std::shared_ptr<session::Session> &value)
{
    const auto data = app::Json(value->snapshot()).dump();
    const auto saved = client_.command(
        {"SET",
         client_.key("session:" + value->id()),
         data,
         "NX",
         "EX",
         std::to_string(ttl_.count())}
    );
    if (saved->type != REDIS_REPLY_STATUS || std::string_view(saved->str, saved->len) != "OK")
    {
        throw unavailable();
    }
}

std::shared_ptr<session::Session>
Storage::parse(const std::string &id, const redisReply &result) const
{
    if (result.type == REDIS_REPLY_NIL)
    {
        return {};
    }
    if (result.type != REDIS_REPLY_STRING || result.len > 4096)
    {
        throw unavailable();
    }
    auto values = app::Json::parse(result.str, result.str + result.len, nullptr, false);
    if (!values.is_object())
    {
        throw unavailable();
    }
    auto restored = std::make_shared<session::Session>(id, ttl_);
    for (auto entry = values.begin(); entry != values.end(); ++entry)
    {
        if (!entry->is_string())
        {
            throw unavailable();
        }
        restored->setValue(entry.key(), entry->get<std::string>());
    }
    return restored;
}

std::shared_ptr<session::Session> Storage::load(const std::string &id)
{
    return parse(id, *client_.command({"GET", client_.key("session:" + id)}));
}

std::shared_ptr<session::Session> Storage::renew(const std::string &id)
{
    return parse(
        id,
        *client_.command(
            {"GETEX", client_.key("session:" + id), "EX", std::to_string(ttl_.count())}
        )
    );
}

void Storage::remove(const std::string &id)
{
    client_.command({"DEL", client_.key("session:" + id)});
}

bool enableRateLimit(
    HttpServer &server,
    const Client &client,
    unsigned auth,
    unsigned other,
    unsigned seconds,
    bool trustLoopbackProxy
)
{
    return server.addMiddleware(
        std::make_shared<RateLimit>(client, auth, other, seconds, trustLoopbackProxy)
    );
}

std::optional<long long> consumeQuota(
    const Client &client, const std::string &bucket, unsigned limit, unsigned windowSeconds
)
{
    if (!limit || !windowSeconds)
    {
        return std::nullopt;
    }
    constexpr auto script =
        "local n=redis.call('INCR',KEYS[1]); "
        "if n==1 or redis.call('TTL',KEYS[1])<0 then redis.call('EXPIRE',KEYS[1],ARGV[1]) end; "
        "return {n,redis.call('TTL',KEYS[1])}";
    const auto verdict =
        client.command({"EVAL", script, "1", client.key(bucket), std::to_string(windowSeconds)});
    if (verdict->type != REDIS_REPLY_ARRAY || verdict->elements != 2 ||
        verdict->element[0]->type != REDIS_REPLY_INTEGER ||
        verdict->element[1]->type != REDIS_REPLY_INTEGER)
    {
        throw unavailable();
    }
    if (verdict->element[0]->integer <= limit)
    {
        return std::nullopt;
    }
    return std::max(1LL, verdict->element[1]->integer);
}
} // namespace http::redis
