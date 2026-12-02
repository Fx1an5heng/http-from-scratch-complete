#include "HttpTcpListener.h"

#include <muduo/net/Acceptor.h>
#include <muduo/net/EventLoop.h>
#include <muduo/net/SocketsOps.h>
#include <muduo/net/TcpConnection.h>

#include <condition_variable>
#include <mutex>
#include <stdexcept>
#include <unordered_map>
#include <utility>
#include <vector>

namespace http
{
struct HttpTcpListener::Connections
{
    std::mutex mutex;
    std::condition_variable changed;
    std::unordered_map<std::string, muduo::net::TcpConnectionPtr> active;
};

HttpTcpListener::HttpTcpListener(
    muduo::net::EventLoop *acceptLoop,
    const muduo::net::InetAddress &address,
    const std::string &name
)
    : acceptLoop_(acceptLoop),
      address_(address),
      name_(name),
      connections_(std::make_shared<Connections>()),
      ioPool_(acceptLoop, name + "-io")
{
}

HttpTcpListener::~HttpTcpListener()
{
    stopAccepting();
    closeConnections();
    std::unique_lock<std::mutex> lock(connections_->mutex);
    connections_->changed.wait(lock, [this] { return connections_->active.empty(); });
    // ioPool_ 析构会在 HttpServer 仍然存活时 join 所有 I/O 线程。
}

void HttpTcpListener::start(
    int ioThreads,
    std::size_t maxConnections,
    muduo::net::ConnectionCallback onConnection,
    muduo::net::MessageCallback onMessage,
    muduo::net::WriteCompleteCallback onWriteComplete
)
{
    acceptLoop_->assertInLoopThread();
    if (ioThreads <= 0 || maxConnections == 0)
    {
        throw std::invalid_argument(
            "TCP listener requires at least one I/O thread and connection slot"
        );
    }
    if (ioPool_.started())
    {
        throw std::logic_error("TCP listener already started");
    }
    maxConnections_ = maxConnections;
    onConnection_ = std::move(onConnection);
    onMessage_ = std::move(onMessage);
    onWriteComplete_ = std::move(onWriteComplete);
    ioPool_.setThreadNum(ioThreads);
    ioPool_.start({});
    acceptor_ = std::make_unique<muduo::net::Acceptor>(acceptLoop_, address_, false);
    acceptor_->setNewConnectionCallback([this](int fd, const muduo::net::InetAddress &peer)
                                        { accept(fd, peer); });
    acceptor_->listen();
}

void HttpTcpListener::accept(int fd, const muduo::net::InetAddress &peer)
{
    acceptLoop_->assertInLoopThread();
    if (connectionCount() >= maxConnections_)
    {
        muduo::net::sockets::close(fd);
        return;
    }
    auto *owner = ioPool_.getNextLoop();
    auto conn = std::make_shared<muduo::net::TcpConnection>(
        owner,
        name_ + "#" + std::to_string(++nextId_),
        fd,
        muduo::net::InetAddress(muduo::net::sockets::getLocalAddr(fd)),
        peer
    );
    conn->setConnectionCallback(onConnection_);
    conn->setMessageCallback(onMessage_);
    conn->setWriteCompleteCallback(onWriteComplete_);
    std::weak_ptr<Connections> registry = connections_;
    conn->setCloseCallback(
        [registry](const muduo::net::TcpConnectionPtr &closed)
        {
            // 先让 handleClose 返回，再在所属循环移除 Channel。
            closed->getLoop()->queueInLoop(
                [registry, closed]
                {
                    closed->connectDestroyed();
                    if (auto connections = registry.lock())
                    {
                        {
                            std::lock_guard<std::mutex> lock(connections->mutex);
                            connections->active.erase(closed->name());
                        }
                        connections->changed.notify_all();
                    }
                }
            );
        }
    );
    {
        std::lock_guard<std::mutex> lock(connections_->mutex);
        connections_->active.emplace(conn->name(), conn);
    }
    owner->queueInLoop([conn] { conn->connectEstablished(); });
}

void HttpTcpListener::stopAccepting()
{
    acceptLoop_->assertInLoopThread();
    acceptor_.reset();
}

void HttpTcpListener::closeConnections()
{
    acceptLoop_->assertInLoopThread();
    std::vector<muduo::net::TcpConnectionPtr> active;
    {
        std::lock_guard<std::mutex> lock(connections_->mutex);
        active.reserve(connections_->active.size());
        for (const auto &entry : connections_->active)
        {
            active.push_back(entry.second);
        }
    }
    for (const auto &conn : active)
    {
        conn->getLoop()->queueInLoop([conn] { conn->forceClose(); });
    }
}

std::size_t HttpTcpListener::connectionCount() const
{
    std::lock_guard<std::mutex> lock(connections_->mutex);
    return connections_->active.size();
}
} // namespace http
