#include "db/DbConnectionPool.h"

#include <stdexcept>
#include <utility>
namespace http::db
{
DbConnectionPool::DbConnectionPool(const DbPoolConfig &config)
    : state_(std::make_shared<State>(config))
{
    if (config.capacity == 0)
    {
        throw std::invalid_argument("DbConnectionPool capacity must be positive");
    }
    state_->idle.reserve(config.capacity);
    for (std::size_t i = 0; i < config.capacity; ++i)
    {
        state_->idle.emplace_back(
            std::make_unique<DbConnection>(config.host, config.user, config.password)
        );
        ++state_->total;
    }
}

DbConnectionPool::Lease DbConnectionPool::acquireFor(std::chrono::milliseconds timeout)
{
    if (timeout.count() < 0)
    {
        throw std::invalid_argument("Negative wait timeout");
    }
    auto state = state_;
    std::unique_lock<std::mutex> lock(state->mutex);
    const bool ready = state->cv.wait_for(
        lock,
        timeout,
        [&state]
        { return state->closed || !state->idle.empty() || state->total < state->config.capacity; }
    );
    if (!ready || state->closed)
    {
        return {};
    }
    if (!state->idle.empty())
    {
        auto connection = std::move(state->idle.back());
        state->idle.pop_back();
        return Lease(state, std::move(connection));
    }

    // Reserve capacity while connecting outside the shared mutex.
    ++state->total;
    lock.unlock();
    std::unique_ptr<DbConnection> connection;
    try
    {
        const auto &config = state->config;
        connection = std::make_unique<DbConnection>(config.host, config.user, config.password);
    }
    catch (...)
    {
        lock.lock();
        --state->total;
        lock.unlock();
        state->cv.notify_one();
        return {};
    }
    lock.lock();
    if (state->closed)
    {
        return {};
    }
    return Lease(state, std::move(connection));
}

DbConnectionPool::Lease::Lease(
    std::shared_ptr<State> state, std::unique_ptr<DbConnection> connection
) noexcept
    : state_(std::move(state)), connection_(std::move(connection))
{
}

DbConnectionPool::Lease::Lease(Lease &&other) noexcept
    : state_(std::move(other.state_)), connection_(std::move(other.connection_))
{
}

DbConnectionPool::Lease &DbConnectionPool::Lease::operator=(Lease &&other) noexcept
{
    if (this != &other)
    {
        release();
        state_ = std::move(other.state_);
        connection_ = std::move(other.connection_);
    }
    return *this;
}

DbConnectionPool::Lease::operator bool() const noexcept
{
    return static_cast<bool>(connection_);
}

DbConnection *DbConnectionPool::Lease::operator->() const noexcept
{
    return connection_.get();
}

DbConnectionPool::Lease::~Lease()
{
    release();
}

void DbConnectionPool::Lease::release() noexcept
{
    // 移走两个资源，使当前 Lease 立即变为空。
    auto connection = std::move(connection_);
    auto state = std::move(state_);
    if (!connection || !state)
    {
        return;
    }

    // 清理单条连接时不持有连接池的 mutex。
    // 清理失败，connection 将在退出函数时自动销毁。
    const bool reusable = connection->resetForReuse();
    {
        std::lock_guard<std::mutex> lock(state->mutex);

        // 清理时 Pool 可能已被其他线程关闭，
        // 所以这里必须重新检查 closed。
        if (!reusable)
        {
            --state->total;
        }
        else if (!state->closed)
        {
            state->idle.push_back(std::move(connection));
        }
    }

    // 先释放互斥锁，再唤醒等待连接的线程。
    state->cv.notify_one();
}

void DbConnectionPool::close() noexcept
{
    auto state = state_;
    std::vector<std::unique_ptr<DbConnection>> discarded;
    {
        std::lock_guard<std::mutex> lock(state->mutex);
        if (state->closed)
        {
            return;
        }
        state->closed = true;
        discarded.swap(state->idle);
    }
    state->cv.notify_all();
}

DbConnectionPool::~DbConnectionPool()
{
    close();
}
} // namespace http::db
