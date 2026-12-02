#include "http/HttpResponse.h"
#include "http/HttpField.h"

#include <charconv>
#include <stdexcept>

namespace http
{
namespace
{
const char *defaultReason(HttpResponse::HttpStatusCode code)
{
    switch (code)
    {
        case HttpResponse::k200Ok:
            return "OK";
        case HttpResponse::k201Created:
            return "Created";
        case HttpResponse::k202Accepted:
            return "Accepted";
        case HttpResponse::k204NoContent:
            return "No Content";
        case HttpResponse::k400BadRequest:
            return "Bad Request";
        case HttpResponse::k401Unauthorized:
            return "Unauthorized";
        case HttpResponse::k403Forbidden:
            return "Forbidden";
        case HttpResponse::k404NotFound:
            return "Not Found";
        case HttpResponse::k408RequestTimeout:
            return "Request Timeout";
        case HttpResponse::k409Conflict:
            return "Conflict";
        case HttpResponse::k413PayloadTooLarge:
            return "Payload Too Large";
        case HttpResponse::k414UriTooLong:
            return "URI Too Long";
        case HttpResponse::k415UnsupportedMediaType:
            return "Unsupported Media Type";
        case HttpResponse::k417ExpectationFailed:
            return "Expectation Failed";
        case HttpResponse::k429TooManyRequests:
            return "Too Many Requests";
        case HttpResponse::k431RequestHeaderFieldsTooLarge:
            return "Request Header Fields Too Large";
        case HttpResponse::k500InternalServerError:
            return "Internal Server Error";
        case HttpResponse::k502BadGateway:
            return "Bad Gateway";
        case HttpResponse::k503ServiceUnavailable:
            return "Service Unavailable";
        case HttpResponse::k504GatewayTimeout:
            return "Gateway Timeout";
        default:
            throw std::invalid_argument("Unsupported HTTP status code");
    }
}
} // namespace

void HttpResponse::appendStatusAndHeaders(muduo::net::Buffer *output) const
{
    const std::string reason = statusMessage_.empty() ? defaultReason(statusCode_) : statusMessage_;

    // 1. 状态行
    output->append(
        version_ + " " + std::to_string(static_cast<int>(statusCode_)) + " " + reason + "\r\n"
    );

    // 2. 遍历响应头
    for (const auto &[key, value] : headers_)
    {
        output->append(key + ": " + value + "\r\n");
    }
    for (const auto &cookie : setCookies_)
    {
        output->append("Set-Cookie: " + cookie + "\r\n");
    }
}

void HttpResponse::appendToBuffer(muduo::net::Buffer *output, bool headersOnly) const
{
    appendStatusAndHeaders(output);
    // 3. 自动计算响应体长度
    if (statusCode_ != k204NoContent)
    {
        output->append("Content-Length: " + std::to_string(body_.size()) + "\r\n");
    }

    // 4. 连接管理
    if (closeConnection_)
    {
        output->append("Connection: close\r\n");
    }
    else
    {
        output->append("Connection: Keep-Alive\r\n");
    }

    // 5. 响应头结束
    output->append("\r\n");

    // 6. 响应体
    if (!headersOnly && statusCode_ != k204NoContent)
    {
        output->append(body_);
    }
}

bool HttpResponse::startEventStream()
{
    if (!sink_ || streamStarted_)
    {
        return false;
    }
    setStatusCode(k200Ok);
    setContentType("text/event-stream");
    addHeader("Cache-Control", "no-cache, no-store");
    addHeader("X-Accel-Buffering", "no");
    muduo::net::Buffer header;
    appendStatusAndHeaders(&header);
    header.append("Transfer-Encoding: chunked\r\nConnection: close\r\n\r\n");
    streamStarted_ = sink_(header.retrieveAllAsString(), false);
    return streamStarted_;
}

bool HttpResponse::sendEvent(const std::string &event, const std::string &data) const
{
    if (!streamStarted_)
    {
        return false;
    }
    if (!field::validName(event) || data.find_first_of("\r\n") != std::string::npos)
    {
        throw std::invalid_argument("Invalid server-sent event");
    }
    const auto payload = "event: " + event + "\ndata: " + data + "\n\n";
    char hex[2 * sizeof(std::size_t)];
    const auto encoded = std::to_chars(hex, hex + sizeof hex, payload.size(), 16);
    return sink_(std::string(hex, encoded.ptr) + "\r\n" + payload + "\r\n", false);
}

void HttpResponse::finishEventStream() const
{
    if (streamStarted_)
    {
        sink_("0\r\n\r\n", true);
    }
}

void HttpResponse::addHeader(const std::string &key, const std::string &value)
{
    if (!field::validName(key) || !field::validValue(value))
    {
        throw std::invalid_argument("Invalid HTTP response header");
    }
    const std::string name = field::lowerName(key);
    if (name == "content-length" || name == "connection" || name == "transfer-encoding")
    {
        throw std::invalid_argument("Reserved HTTP response header");
    }
    if (name == "set-cookie")
    {
        setCookies_.push_back(value);
        return;
    }
    headers_[name] = value;
}

void HttpResponse::setStatusCode(HttpStatusCode code)
{
    defaultReason(code);
    statusCode_ = code;
    statusMessage_.clear();
}

void HttpResponse::setStatusMessage(const std::string &message)
{
    if (!field::validValue(message))
    {
        throw std::invalid_argument("Invalid HTTP reason phrase");
    }
    statusMessage_ = message;
}
} // namespace http
