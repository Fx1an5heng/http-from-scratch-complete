#include "http/HttpContext.h"
#include "http/HttpField.h"

#include <muduo/net/Buffer.h>

#include <algorithm>
#include <arpa/inet.h>
#include <charconv>
#include <string>
#include <string_view>

namespace http
{
namespace
{
bool validHost(std::string_view value)
{
    if (value.empty())
    {
        return false;
    }
    std::string_view port;
    if (value.front() == '[')//[::1]:8080
    {
        auto end = value.find(']');
        if (end == std::string_view::npos)
        {
            return false;
        }
        std::string address(value.substr(1, end - 1));
        in6_addr binary{};
        if (inet_pton(AF_INET6, address.c_str(), &binary) != 1)
        {
            return false;
        }
        auto rest = value.substr(end + 1);
        if (rest.empty())
        {
            return true;
        }
        if (rest.front() != ':')
        {
            return false;
        }
        port = rest.substr(1);
    }
    else//my-api.example.com:8080
    {
        auto colon = value.find(':');
        auto host = value.substr(0, colon);
        if (host.empty())
        {
            return false;
        }
        for (unsigned char c : host)
        {
            const bool valid = (c >= 'a' && c <= 'z') || (c >= 'A' && c <= 'Z') ||
                (c >= '0' && c <= '9') || c == '.' || c == '-';
            if (!valid)
            {
                return false;
            }
        }

        // 按当前项目支持的 DNS 名称规则检查。
        if (host.back() == '.')
        {
            host.remove_suffix(1);
        }
        if (host.empty() || host.size() > 253)
        {
            return false;
        }
        while (!host.empty())
        {
            auto dot = host.find('.');
            auto label = host.substr(0, dot);
            if (label.empty() || label.size() > 63 || label.front() == '-' || label.back() == '-')
            {
                return false;
            }
            if (dot == std::string_view::npos)
            {
                break;
            }
            host.remove_prefix(dot + 1);
            if (host.empty())
            {
                return false;
            }
        }
        if (colon == std::string_view::npos)
        {
            return true;
        }
        port = value.substr(colon + 1);
    }
    if (port.empty())
    {
        return false;
    }
    unsigned int number = 0;
    auto result = std::from_chars(port.data(), port.data() + port.size(), number);
    return result.ec == std::errc{} && result.ptr == port.data() + port.size() && number > 0 &&
        number <= 65535;
}

std::string_view trim(std::string_view value)
{
    const auto first = value.find_first_not_of(" \t");
    if (first == std::string_view::npos)
    {
        return {};
    }
    return value.substr(first, value.find_last_not_of(" \t") - first + 1);
}

std::string_view takeToken(std::string_view &input)
{
    std::size_t length = 0;
    while (length < input.size() && field::validName(input.substr(length, 1)))
    {
        ++length;
    }
    const auto token = input.substr(0, length);
    input.remove_prefix(length);
    return token;
}

bool takeExtensionValue(std::string_view &input)
{
    if (input.empty() || input.front() != '"')
    {
        return !takeToken(input).empty();
    }
    input.remove_prefix(1);
    while (!input.empty())
    {
        const char c = input.front();
        input.remove_prefix(1);
        if (c == '"')
        {
            return true;
        }
        if (c == '\\' && !input.empty())
        {
            input.remove_prefix(1);
        }
    }
    return false;
}

bool validChunkExtensions(std::string_view input)
{
    if (!field::validValue(input))
    {
        return false;
    }
    input = trim(input);
    while (!input.empty())
    {
        if (input.front() != ';')
        {
            return false;
        }
        input = trim(input.substr(1));
        if (takeToken(input).empty())
        {
            return false;
        }
        input = trim(input);
        if (!input.empty() && input.front() == '=')
        {
            input = trim(input.substr(1));
            if (!takeExtensionValue(input))
            {
                return false;
            }
            input = trim(input);
        }
    }
    return true;
}
} // namespace

bool HttpContext::finishHeaders()
{
    const bool http11 = request_.version() == "HTTP/1.1";
    const bool hasHost = request_.hasHeader("Host");
    if ((!hasHost && http11) || (hasHost && !validHost(request_.getHeader("Host"))))
    {
        return fail(ParseError::kBadRequest);
    }
    const bool hasLength = request_.hasHeader("Content-Length");
    if (request_.hasHeader("Transfer-Encoding"))
    {
        if (!http11 || hasLength ||
            field::lowerName(request_.getHeader("Transfer-Encoding")) != "chunked")
        {
            return fail(ParseError::kBadRequest);
        }
        state_ = kExpectChunkSize;
    }
    else
    {
        std::size_t length = 0;
        if (hasLength)
        {
            const auto value = request_.getHeader("Content-Length");
            const auto end = value.data() + value.size();
            const auto result = std::from_chars(value.data(), end, length);
            if (result.ec != std::errc{} || result.ptr != end)
            {
                return fail(ParseError::kBadRequest);
            }
        }
        if (length > kMaxBodyBytes)
        {
            return fail(ParseError::kBodyTooLarge);
        }
        request_.setContentLength(length);
        state_ = length == 0 ? kGotAll : kExpectBody;
    }
    if (request_.hasHeader("Expect"))//投石问路
    {
        if (!http11 || field::lowerName(request_.getHeader("Expect")) != "100-continue")
        {
            return fail(ParseError::kExpectationFailed);
        }
        sendContinue_ = state_ != kGotAll;
    }
    return true;
}

bool HttpContext::readChunkSize(std::string_view line)
{
    const auto extension = line.find_first_of(" \t;");
    const auto digits = line.substr(0, extension);
    if (digits.empty())
    {
        return fail(ParseError::kBadRequest);
    }
    const auto end = digits.data() + digits.size();
    std::size_t size = 0;
    const auto result = std::from_chars(digits.data(), end, size, 16);
    if (result.ptr != end)
    {
        return fail(ParseError::kBadRequest);
    }
    if (result.ec == std::errc::result_out_of_range || size > kMaxBodyBytes - decodedBody_.size())
    {
        return fail(ParseError::kBodyTooLarge);
    }
    if (result.ec != std::errc{} ||
        (extension != std::string_view::npos && !validChunkExtensions(line.substr(extension))))
    {
        return fail(ParseError::kBadRequest);
    }
    chunkRemaining_ = size;
    state_ = size == 0 ? kExpectTrailers : kExpectChunkData;
    return true;
}

bool HttpContext::readTrailer(std::string_view line)
{
    if (line.empty())
    {
        request_.setContentLength(decodedBody_.size());//让上层感觉不到分块拼接
        request_.setBody(std::move(decodedBody_));
        state_ = kGotAll;
        return true;
    }
    const auto colon = line.find(':');
    const auto name = line.substr(0, colon);
    if (colon == std::string_view::npos || !field::validName(name) ||
        !field::validValue(line.substr(colon + 1)))
    {
        return fail(ParseError::kBadRequest);
    }

    // Trailer 不进入应用头部，尤其不能改写 framing、路由或认证。
    const auto lower = field::lowerName(std::string(name));
    if (lower == "content-length" || lower == "transfer-encoding" || lower == "host" ||
        lower == "connection" || lower == "trailer" || lower == "te" || lower == "upgrade" ||
        lower == "expect" || lower == "authorization" || lower == "proxy-authorization" ||
        lower == "cookie" || lower == "content-type" || lower == "content-encoding" ||
        lower == "content-range")
    {
        return fail(ParseError::kBadRequest);
    }
    return true;
}

bool HttpContext::parseRequest(muduo::net::Buffer *buf)
{
    if (error_ != ParseError::kNone)
    {
        return false;
    }
    while (state_ != kGotAll)
    {
        if (state_ == kExpectBody)
        {
            const auto length = request_.contentLength();
            if (buf->readableBytes() < length)
            {
                return true;
            }
            request_.setBody(buf->retrieveAsString(length));
            state_ = kGotAll;
            continue;
        }
        if (state_ == kExpectChunkData)
        {
            const auto available = std::min(chunkRemaining_, buf->readableBytes());
            decodedBody_.append(buf->peek(), available);
            buf->retrieve(available);
            chunkRemaining_ -= available;
            if (chunkRemaining_ != 0)
            {
                return true;
            }
            state_ = kExpectChunkEnd;
            continue;
        }
        if (state_ == kExpectChunkEnd)
        {
            if (buf->readableBytes() < 2)
            {
                return true;
            }
            if (std::string_view(buf->peek(), 2) != "\r\n")
            {
                return fail(ParseError::kBadRequest);
            }
            if (chunkMetadataBytes_ + 2 > kMaxChunkMetadataBytes)
            {
                return fail(ParseError::kHeadersTooLarge);
            }
            chunkMetadataBytes_ += 2;
            buf->retrieve(2);
            state_ = kExpectChunkSize;
            continue;
        }
        const bool requestLine = state_ == kExpectRequestLine;
        const bool chunkLine = state_ == kExpectChunkSize || state_ == kExpectTrailers;
        const auto remaining = requestLine
            ? kMaxRequestLineBytes
            : (chunkLine ? kMaxChunkMetadataBytes - chunkMetadataBytes_
                         : kMaxHeaderBytes - headerBytes_);
        const auto tooLarge =
            requestLine ? ParseError::kRequestLineTooLong : ParseError::kHeadersTooLarge;
        if (remaining < 2)
        {
            return fail(tooLarge);
        }
        const char *crlf = buf->findCRLF();
        if (!crlf)
        {
            if (buf->readableBytes() >= remaining)
            {
                return fail(tooLarge);
            }
            return true;
        }
        const char *begin = buf->peek();
        const std::string_view line(begin, static_cast<std::size_t>(crlf - begin));
        const auto wireBytes = line.size() + 2;
        if (wireBytes > remaining)
        {
            return fail(tooLarge);
        }
        switch (state_)
        {
            case kExpectRequestLine:
                if (!processRequestLine(begin, crlf))
                {
                    return fail(ParseError::kBadRequest);
                }
                state_ = kExpectHeaders;
                break;
            case kExpectHeaders:
                if (line.empty())
                {
                    if (!finishHeaders())
                    {
                        return false;
                    }
                }
                else
                {
                    const auto colon = line.find(':');
                    if (colon == std::string_view::npos ||
                        !request_.addHeader(
                            std::string(line.substr(0, colon)),
                            std::string(trim(line.substr(colon + 1)))
                        ))
                    {
                        return fail(ParseError::kBadRequest);
                    }
                }
                headerBytes_ += wireBytes;
                break;
            case kExpectChunkSize:
                if (!readChunkSize(line))
                {
                    return false;
                }
                chunkMetadataBytes_ += wireBytes;
                break;
            case kExpectTrailers:
                if (!readTrailer(line))
                {
                    return false;
                }
                chunkMetadataBytes_ += wireBytes;
                break;
            default:
                return fail(ParseError::kBadRequest);
        }
        buf->retrieveUntil(crlf + 2);
    }
    return true;
}

bool HttpContext::processRequestLine(const char *begin, const char *end)
{
    // 1. 找第一个空格，提取请求方法
    const char *space1 = std::find(begin, end, ' ');
    if (space1 == end || !request_.setMethod(begin, space1))
    {
        return false;
    }

    // 2. 找第二个空格，确定请求目标范围
    const char *pathBegin = space1 + 1;
    const char *space2 = std::find(pathBegin, end, ' ');
    if (space2 == end || pathBegin == space2)
    {
        return false;
    }
    if (*pathBegin != '/')
    {
        return false;
    }
    for (const char *p = pathBegin; p != space2; ++p)
    {
        const unsigned char c = static_cast<unsigned char>(*p);
        if (c <= 32 || c >= 127 || c == '#' || c == '\\')
        {
            return false;
        }
    }

    // 3. 分离路径和查询参数
    const char *question = std::find(pathBegin, space2, '?');
    if (question == pathBegin)
    {
        return false;
    }
    request_.setPath(pathBegin, question);
    if (question != space2)
    {
        request_.setQueryParameters(question + 1, space2);
    }

    // 4. 提取HTTP版本
    std::string version(space2 + 1, end);
    if (version != "HTTP/1.1" && version != "HTTP/1.0")
    {
        return false;
    }
    request_.setVersion(version);
    return true;
}
} // namespace http
