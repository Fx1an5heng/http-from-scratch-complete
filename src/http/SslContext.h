#pragma once

#include "http/SslConfig.h"

#include <memory>
#include <openssl/ssl.h>

namespace http
{
class SslContext
{
public:
    explicit SslContext(const SslConfig &config);
    SSL_CTX *get() const
    {
        return context_.get();
    }

private:
    std::unique_ptr<SSL_CTX, decltype(&SSL_CTX_free)> context_;
};
} // namespace http
