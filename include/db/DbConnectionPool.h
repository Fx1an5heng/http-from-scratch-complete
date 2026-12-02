#pragma once

#include "db/DbConnection.h"

#include <chrono>
#include <condition_variable>
#include <cstddef>
#include <memory>
#include <mutex>
#include <string>
#include <utility>
#include <vector>

namespace http::db
{
struct DbPoolConfig
{
    std::string host;
    std::string user;
    std::string password;
    std::size_t capacity = 2;
};

class DbConnectionPool
{
private:
    struct State;

public:
    class Lease
    {
    public:
        Lease() noexcept = default;
        ~Lease();

        Lease(const Lease &) = delete;
        Lease &operator=(const Lease &) = delete;

        Lease(Lease &&other) noexcept;
        Lease &operator=(Lease &&other) noexcept;

        explicit operator bool() const noexcept;
        DbConnection *operator->() const noexcept;

        void release() noexcept;

    private:
        friend class DbConnectionPool;

        Lease(std::shared_ptr<State> state, std::unique_ptr<DbConnection> connection) noexcept;

        std::shared_ptr<State> state_;
        std::unique_ptr<DbConnection> connection_;
    };

    explicit DbConnectionPool(const DbPoolConfig &config);
    ~DbConnectionPool();

    DbConnectionPool(const DbConnectionPool &) = delete;
    DbConnectionPool &operator=(const DbConnectionPool &) = delete;

    DbConnectionPool(DbConnectionPool &&) = delete;
    DbConnectionPool &operator=(DbConnectionPool &&) = delete;

    Lease acquireFor(std::chrono::milliseconds timeout);
    void close() noexcept;

private:
    struct State
    {
        explicit State(DbPoolConfig settings) : config(std::move(settings))
        {
        }
        const DbPoolConfig config;
        std::size_t total = 0;
        std::mutex mutex;
        std::condition_variable cv;
        std::vector<std::unique_ptr<DbConnection>> idle;
        bool closed = false;
    };

    std::shared_ptr<State> state_;
};
} // namespace http::db
