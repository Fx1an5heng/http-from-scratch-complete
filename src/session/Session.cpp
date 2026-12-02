#include "session/Session.h"

#include <stdexcept>
#include <utility>

namespace http::session
{
Session::Session(std::string id, std::chrono::seconds ttl)
    : id_(std::move(id)), ttl_(ttl), expiresAt_(std::chrono::steady_clock::now())
{
    if (id_.empty() || ttl_ <= std::chrono::seconds::zero())
    {
        throw std::invalid_argument("Session requires valid id and positive ttl");
    }
    expiresAt_ += ttl_;
}

const std::string &Session::id() const noexcept
{
    return id_;
}

bool Session::isExpired() const
{
    std::lock_guard<std::mutex> lock(mutex_);
    return std::chrono::steady_clock::now() >= expiresAt_;
}

bool Session::tryRefresh()
{
    std::lock_guard<std::mutex> lock(mutex_);
    const auto now = std::chrono::steady_clock::now(); // 保证过期和更新是同一时间
    if (now >= expiresAt_)
    {
        return false;
    }
    expiresAt_ = now + ttl_;
    return true;
}

void Session::setValue(std::string key, std::string value)
{
    std::lock_guard<std::mutex> lock(mutex_);
    data_[std::move(key)] = std::move(value);
}

std::optional<std::string> Session::getValue(const std::string &key) const
{ // 这里返回的是副本
    std::lock_guard<std::mutex> lock(mutex_);
    auto it = data_.find(key);
    if (it == data_.end())
    {
        return std::nullopt;
    }
    return it->second;
}

void Session::removeValue(const std::string &key)
{
    std::lock_guard<std::mutex> lock(mutex_);
    data_.erase(key);
}

std::unordered_map<std::string, std::string> Session::snapshot() const
{
    std::lock_guard<std::mutex> lock(mutex_);
    return data_;
}
} // namespace http::session
