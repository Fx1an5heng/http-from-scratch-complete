#pragma once

#include "session/Session.h"

#include <memory>
#include <mutex>
#include <string>
#include <unordered_map>

namespace http::session
{

class SessionStorage
{
  public:
    virtual ~SessionStorage() = default;

    virtual void save(const std::shared_ptr<Session> &session) = 0;

    virtual std::shared_ptr<Session> load(const std::string &sessionId) = 0;

    virtual std::shared_ptr<Session> renew(const std::string &sessionId);

    virtual void remove(const std::string &sessionId) = 0;
};

class MemorySessionStorage : public SessionStorage
{
  public:
    void save(const std::shared_ptr<Session> &session) override;

    std::shared_ptr<Session> load(const std::string &sessionId) override;

    std::shared_ptr<Session> renew(const std::string &sessionId) override;

    void remove(const std::string &sessionId) override;

  private:
    std::mutex mutex_;
    std::chrono::steady_clock::time_point nextSweep_{};

    std::unordered_map<std::string, std::shared_ptr<Session>> sessions_;
};

} // namespace http::session