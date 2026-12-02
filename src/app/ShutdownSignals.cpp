#include "ShutdownSignals.h"
#include "http/HttpServer.h"

#include <muduo/net/EventLoop.h>

#include <atomic>
#include <cerrno>
#include <cstdint>
#include <sched.h>
#include <sys/eventfd.h>
#include <system_error>
#include <unistd.h>

namespace http::app
{
namespace
{
static_assert(std::atomic<int>::is_always_lock_free);
std::atomic<int> signalFd{-1};
std::atomic<int> activeSignalHandlers{0};

void wakeOnSignal(int) noexcept
{
    const int savedErrno = errno;
    ++activeSignalHandlers;
    const int fd = signalFd.load();
    if (fd >= 0)
    {
        const std::uint64_t value = 1;
        while (write(fd, &value, sizeof value) == -1 && errno == EINTR)
        {
        }
    }
    --activeSignalHandlers;
    errno = savedErrno;
}
} // namespace

ShutdownSignals::ShutdownSignals(muduo::net::EventLoop &loop, HttpServer &server)
    : loop_(loop), server_(server)
{
    fd_ = eventfd(0, EFD_NONBLOCK | EFD_CLOEXEC);
    if (fd_ < 0)
    {
        throw std::system_error(errno, std::generic_category(), "eventfd");
    }
    int unused = -1;
    if (!signalFd.compare_exchange_strong(unused, fd_))
    {
        close(fd_);
        throw std::logic_error("Only one ShutdownSignals instance can own process signals");
    }
    struct sigaction action{};
    action.sa_handler = wakeOnSignal;
    action.sa_flags = SA_RESTART;
    sigemptyset(&action.sa_mask);
    const bool interruptReady = sigaction(SIGINT, &action, &originalInterrupt_) == 0;
    const bool terminateReady =
        interruptReady && sigaction(SIGTERM, &action, &originalTerminate_) == 0;
    if (!terminateReady)
    {
        const int error = errno;
        if (interruptReady)
        {
            sigaction(SIGINT, &originalInterrupt_, nullptr);
        }
        signalFd.store(-1);
        while (activeSignalHandlers.load() != 0)
        {
            sched_yield();
        }
        close(fd_);
        throw std::system_error(error, std::generic_category(), "sigaction");
    }
    try
    {
        channel_.emplace(&loop_, fd_);
        channel_->setReadCallback([this](muduo::Timestamp) { onSignal(); });
        channel_->enableReading();
    }
    catch (...)
    {
        sigaction(SIGTERM, &originalTerminate_, nullptr);
        sigaction(SIGINT, &originalInterrupt_, nullptr);
        signalFd.store(-1);
        while (activeSignalHandlers.load() != 0)
        {
            sched_yield();
        }
        close(fd_);
        throw;
    }
}

ShutdownSignals::~ShutdownSignals()
{
    if (timer_)
    {
        loop_.cancel(*timer_);
    }
    channel_->disableAll();
    channel_->remove();
    channel_.reset();

    // Stop signal-side writes before closing the fd. Signals may run on threads
    // created by a dependency before main() and therefore outside our signal mask.
    signalFd.store(-1);
    sigaction(SIGTERM, &originalTerminate_, nullptr);
    sigaction(SIGINT, &originalInterrupt_, nullptr);
    while (activeSignalHandlers.load() != 0)
    {
        sched_yield();
    }
    close(fd_);
}

void ShutdownSignals::onSignal()
{
    std::uint64_t count = 0;
    const auto size = read(fd_, &count, sizeof count);
    if (size != sizeof count || timer_ || flushDeadline_)
    {
        return;
    }
    server_.beginShutdown();
    pollDrain();
}

void ShutdownSignals::pollDrain()
{
    timer_.reset();
    // The worker count can reach zero after a worker queues the response.
    // Inspect the socket queues behind those response callbacks.
    if (server_.inFlightTasks() == 0)
    {
        loop_.queueInLoop(
            [this]
            {
                const auto now = std::chrono::steady_clock::now();
                if (!flushDeadline_)
                {
                    // 主循环已处理完这一轮的 Channel 事件，可以安全移除 Acceptor。
                    server_.stopAccepting();
                    flushDeadline_ = now + std::chrono::seconds(2);
                }
                if (!closingConnections_ && (!server_.hasPendingWrites() || now >= *flushDeadline_))
                {
                    closingConnections_ = true;
                    server_.closeConnections();
                }
                if (closingConnections_ && !server_.hasConnections())
                {
                    loop_.quit();
                    return;
                }
                timer_ = loop_.runAfter(0.02, [this] { pollDrain(); });
            }
        );
        return;
    }
    timer_ = loop_.runAfter(0.02, [this] { pollDrain(); });
}
} // namespace http::app
