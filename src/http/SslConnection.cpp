#include "SslConnection.h"
#include "SslContext.h"

#include <muduo/net/TcpConnection.h>
#include <openssl/err.h>

#include <algorithm>
#include <array>
#include <stdexcept>

namespace http
{
namespace
{
constexpr std::size_t kRecordBytes = 16 * 1024;
constexpr std::size_t kMaxWireInput = 256 * 1024;
} // namespace

SslConnection::SslConnection(const SslContext &context) : ssl_(SSL_new(context.get()), SSL_free)
{
    std::unique_ptr<BIO, decltype(&BIO_free)> incoming(BIO_new(BIO_s_mem()), BIO_free);
    std::unique_ptr<BIO, decltype(&BIO_free)> outgoing(BIO_new(BIO_s_mem()), BIO_free);
    if (!ssl_ || !incoming || !outgoing)
    {
        throw std::runtime_error("Cannot allocate TLS connection");
    }
    // SSL owns both BIOs after these calls. An empty input BIO requests another read.
    BIO_set_mem_eof_return(incoming.get(), -1);
    SSL_set0_rbio(ssl_.get(), incoming.release());
    SSL_set0_wbio(ssl_.get(), outgoing.release());
    SSL_set_accept_state(ssl_.get());
}

bool SslConnection::established() const
{
    return SSL_is_init_finished(ssl_.get()) == 1;
}

void SslConnection::flush(muduo::net::TcpConnection &transport)
{
    auto *outgoing = SSL_get_wbio(ssl_.get());
    std::array<char, kRecordBytes> bytes;
    std::size_t count = 0;
    while (BIO_read_ex(outgoing, bytes.data(), bytes.size(), &count) == 1 && count)
    {
        transport.send(bytes.data(), static_cast<int>(count));
    }
}

bool SslConnection::receive(
    muduo::net::TcpConnection &transport, muduo::net::Buffer &wire, std::size_t inputLimit
)
{
    auto *incoming = SSL_get_rbio(ssl_.get());
    const auto size = wire.readableBytes();
    if (size > kMaxWireInput || BIO_ctrl_pending(incoming) > kMaxWireInput - size)
    {
        return false;
    }
    std::size_t written = 0;
    if (size && (BIO_write_ex(incoming, wire.peek(), size, &written) != 1 || written != size))
    {
        return false;
    }
    wire.retrieve(size);
    if (!established())
    {
        ERR_clear_error();
        const int status = SSL_accept(ssl_.get());
        const int error = status == 1 ? SSL_ERROR_NONE : SSL_get_error(ssl_.get(), status);
        flush(transport);
        if (status != 1)
        {
            return error == SSL_ERROR_WANT_READ;
        }
    }
    std::array<char, kRecordBytes> bytes;
    for (;;)
    {
        std::size_t count = 0;
        ERR_clear_error();
        const int status = SSL_read_ex(ssl_.get(), bytes.data(), bytes.size(), &count);
        const int error = status == 1 ? SSL_ERROR_NONE : SSL_get_error(ssl_.get(), status);
        flush(transport);
        if (status != 1)
        {
            if (error == SSL_ERROR_ZERO_RETURN)
            {
                peerClosed_ = true;
                close(transport);
                return true;
            }
            return error == SSL_ERROR_WANT_READ;
        }
        if (plaintext_.readableBytes() > inputLimit ||
            count > inputLimit - plaintext_.readableBytes())
        {
            return false;
        }
        plaintext_.append(bytes.data(), count);
    }
}

bool SslConnection::send(muduo::net::TcpConnection &transport, std::string_view bytes)
{
    if (!established())
    {
        return false;
    }
    while (!bytes.empty())
    {
        const auto size = std::min(bytes.size(), kRecordBytes);
        std::size_t count = 0;
        ERR_clear_error();
        if (SSL_write_ex(ssl_.get(), bytes.data(), size, &count) != 1 || count == 0)
        {
            return false;
        }
        flush(transport);
        bytes.remove_prefix(count);
    }
    return true;
}

void SslConnection::close(muduo::net::TcpConnection &transport)
{
    if (established())
    {
        ERR_clear_error();
        SSL_shutdown(ssl_.get());
        flush(transport);
    }
    transport.shutdown();
    transport.forceCloseWithDelay(2);
}
} // namespace http
