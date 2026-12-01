#include "SslContext.h"

#include <stdexcept>

namespace http
{
SslContext::SslContext(const SslConfig &config)
    : context_(SSL_CTX_new(TLS_server_method()), SSL_CTX_free)
{
    if (!context_ || SSL_CTX_set_min_proto_version(context_.get(), TLS1_2_VERSION) != 1)
    {
        throw std::runtime_error("Cannot initialize server TLS context");
    }
    SSL_CTX_set_options(context_.get(), SSL_OP_NO_COMPRESSION | SSL_OP_NO_RENEGOTIATION);
    if (SSL_CTX_use_certificate_chain_file(context_.get(), config.certificateChain.c_str()) != 1 ||
        SSL_CTX_use_PrivateKey_file(context_.get(), config.privateKey.c_str(), SSL_FILETYPE_PEM) !=
            1 ||
        SSL_CTX_check_private_key(context_.get()) != 1)
    {
        throw std::runtime_error("Cannot load TLS certificate chain or matching PEM private key");
    }
}
} // namespace http
