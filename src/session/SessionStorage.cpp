#include "session/SessionStorage.h"

#include <stdexcept>

namespace http::session
{
std::shared_ptr<Session> SessionStorage::renew(const std::string &id)
{
    auto value = load(id);
    if (!value || !value->tryRefresh())
    {
        return {};
    }
    return value;
}

void MemorySessionStorage::save(const std::shared_ptr<Session> &session)
{ // 这里我们必须使用引用，因为mutex不允许复制行为
    if (!session)
    {
        throw std::invalid_argument("Cannot save a null session");
    }
    std::lock_guard<std::mutex> lock(mutex_);
    constexpr std::size_t maxSessions = 10000;
    const auto now = std::chrono::steady_clock::now();
    if (now >= nextSweep_ || sessions_.size() >= maxSessions)
    {
        for (auto it = sessions_.begin(); it != sessions_.end();)
        {
            if (it->second->isExpired())
            {
                it = sessions_.erase(it);
            }
            else
            {
                ++it;
            }
        }
        nextSweep_ = now + std::chrono::minutes(1);
    }
    if (sessions_.size() >= maxSessions && sessions_.count(session->id()) == 0)
    {
        throw std::runtime_error("In-memory session capacity reached");
    }
    if (!sessions_.emplace(session->id(), session).second)
    {
        throw std::logic_error("Session ID already exists");
    }
} // shared_ptr能保活

std::shared_ptr<Session> MemorySessionStorage::load(const std::string &sessionId)
{
    std::lock_guard<std::mutex> lock(mutex_);
    auto it = sessions_.find(sessionId);
    if (it == sessions_.end())
    {
        return nullptr;
    }
    if (it->second->isExpired())
    {
        sessions_.erase(it); // 惰性过期清理
        return nullptr;
    }
    return it->second;
}

std::shared_ptr<Session> MemorySessionStorage::renew(const std::string &sessionId)
{
    std::lock_guard<std::mutex> lock(mutex_);
    auto it = sessions_.find(sessionId);
    if (it == sessions_.end())
    {
        return {};
    }
    if (it->second->tryRefresh())
    {
        return it->second;
    }
    sessions_.erase(it);
    return {};
}

void MemorySessionStorage::remove(const std::string &sessionId)
{
    std::lock_guard<std::mutex> lock(mutex_);
    sessions_.erase(sessionId);
}
} // namespace http::session
