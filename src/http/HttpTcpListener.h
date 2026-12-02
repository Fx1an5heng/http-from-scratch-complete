#pragma once

#include <muduo/net/Callbacks.h>
#include <muduo/net/EventLoopThreadPool.h>
#include <muduo/net/InetAddress.h>

#include <cstddef>
#include <memory>
#include <string>

namespace muduo::net
{
class Acceptor;
}

namespace http
{
// 接收连接在主循环，连接的 Channel 和收发始终在它自己的 I/O 循环。
class HttpTcpListener
{
public:
    HttpTcpListener(
        muduo::net::EventLoop *acceptLoop,
        const muduo::net::InetAddress &address,
        const std::string &name
    );
    ~HttpTcpListener();

    void start(
        int ioThreads,
        std::size_t maxConnections,
        muduo::net::ConnectionCallback onConnection,
        muduo::net::MessageCallback onMessage,
        muduo::net::WriteCompleteCallback onWriteComplete
    );
    void stopAccepting();
    void closeConnections();
    std::size_t connectionCount() const;

private:
    struct Connections;

    void accept(int fd, const muduo::net::InetAddress &peer);

    muduo::net::EventLoop *acceptLoop_;
    const muduo::net::InetAddress address_;
    const std::string name_;
    std::unique_ptr<muduo::net::Acceptor> acceptor_;
    std::shared_ptr<Connections> connections_;
    muduo::net::ConnectionCallback onConnection_;
    muduo::net::MessageCallback onMessage_;
    muduo::net::WriteCompleteCallback onWriteComplete_;
    std::size_t maxConnections_ = 0;
    std::size_t nextId_ = 0;
    muduo::net::EventLoopThreadPool ioPool_;
};
} // namespace http
