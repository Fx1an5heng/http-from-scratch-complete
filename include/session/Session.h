#pragma once

#include <chrono>
#include <mutex>
#include <optional>
#include <string>
#include <unordered_map>

namespace http::session
{

class Session
{
  public:
    Session(std::string id, std::chrono::seconds ttl);

    const std::string &id() const noexcept;

    bool isExpired() const;
    bool tryRefresh();

    void setValue(std::string key, std::string value);

    std::optional<std::string> getValue(const std::string &key) const;

    void removeValue(const std::string &key);

    std::unordered_map<std::string, std::string> snapshot() const;

  private:
    std::string id_;
    std::chrono::seconds ttl_;
    std::chrono::steady_clock::time_point expiresAt_;

    mutable std::mutex mutex_;
    std::unordered_map<std::string, std::string> data_;
};

} // namespace http::session