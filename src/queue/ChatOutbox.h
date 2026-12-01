#pragma once

#include <atomic>
#include <condition_variable>
#include <cstdint>
#include <mutex>
#include <string>
#include <thread>

namespace http::db
{
class DbConnectionPool;
}

namespace http::queue
{
struct Config
{
    std::string host;
    unsigned short port;
    std::string user;
    std::string password;
    std::string virtualHost;
    std::string queue;
};

class ChatOutbox
{
  public:
    ChatOutbox(db::DbConnectionPool &pool, Config config);
    ~ChatOutbox();

    void start();
    std::string metrics() const;

  private:
    void run();

    db::DbConnectionPool &pool_;
    Config config_;
    std::mutex mutex_;
    std::condition_variable changed_;
    bool stopping_ = false;
    std::atomic<std::uint64_t> errors_{0};
    std::atomic<std::uint64_t> quarantined_{0};
    std::thread worker_;
};
} // namespace http::queue
