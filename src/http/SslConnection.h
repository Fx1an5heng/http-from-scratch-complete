#pragma once

#include <memory>
#include <muduo/net/Buffer.h>
#include <openssl/ssl.h>
#include <string_view>

namespace muduo::net
{
class TcpConnection;
}

namespace http
{
class SslContext;

// The connection's I/O thread owns this object and both BIOs.
class SslConnection
{
public:
    explicit SslConnection(const SslContext &context);

    bool established() const;
    bool peerClosed() const noexcept
    {
        return peerClosed_;
    }
    bool
    receive(muduo::net::TcpConnection &transport, muduo::net::Buffer &wire, std::size_t inputLimit);
    bool send(muduo::net::TcpConnection &transport, std::string_view bytes);
    void close(muduo::net::TcpConnection &transport);
    muduo::net::Buffer &input()
    {
        return plaintext_;
    }

private:
    void flush(muduo::net::TcpConnection &transport);
    std::unique_ptr<SSL, decltype(&SSL_free)> ssl_;
    muduo::net::Buffer plaintext_;
    bool peerClosed_ = false;
};
} // namespace http
