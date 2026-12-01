#pragma once

#include <muduo/net/Channel.h>
#include <muduo/net/TimerId.h>

#include <chrono>
#include <optional>
#include <signal.h>

namespace http
{
class HttpServer;
}

namespace http::app
{
class ShutdownSignals
{
  public:
    ShutdownSignals(muduo::net::EventLoop &loop, HttpServer &server);
    ~ShutdownSignals();

    ShutdownSignals(const ShutdownSignals &) = delete;
    ShutdownSignals &operator=(const ShutdownSignals &) = delete;

  private:
    void onSignal();
    void pollDrain();

    muduo::net::EventLoop &loop_;
    HttpServer &server_;
    struct sigaction originalInterrupt_{};
    struct sigaction originalTerminate_{};
    int fd_ = -1;
    std::optional<muduo::net::Channel> channel_;
    std::optional<muduo::net::TimerId> timer_;
    std::optional<std::chrono::steady_clock::time_point> flushDeadline_;
    bool closingConnections_ = false;
};
} // namespace http::app
