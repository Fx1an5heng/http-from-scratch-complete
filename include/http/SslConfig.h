#pragma once

#include <string>

namespace http
{
struct SslConfig
{
    std::string certificateChain;
    std::string privateKey;
};
} // namespace http
