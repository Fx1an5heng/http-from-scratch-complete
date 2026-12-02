#pragma once
#include <muduo/net/Buffer.h>

#include <functional>
#include <map>
#include <string>
#include <vector>

namespace http
{
class HttpResponse
{
public:
    enum HttpStatusCode
    {
        kUnknown = 0,
        k200Ok = 200,
        k201Created = 201,
        k202Accepted = 202,
        k204NoContent = 204,
        k400BadRequest = 400,
        k401Unauthorized = 401,
        k403Forbidden = 403,
        k404NotFound = 404,
        k408RequestTimeout = 408,
        k409Conflict = 409,
        k413PayloadTooLarge = 413,
        k414UriTooLong = 414,
        k415UnsupportedMediaType = 415,
        k417ExpectationFailed = 417,
        k429TooManyRequests = 429,
        k431RequestHeaderFieldsTooLarge = 431,
        k500InternalServerError = 500,
        k502BadGateway = 502,
        k503ServiceUnavailable = 503,
        k504GatewayTimeout = 504
    };

    HttpStatusCode statusCode() const
    {
        return statusCode_;
    }

    // 设置响应数据
    void setStatusCode(HttpStatusCode code);

    void setStatusMessage(const std::string &message);

    void addHeader(const std::string &key, const std::string &value);

    void setContentType(const std::string &type)
    {
        addHeader("Content-Type", type);
    }

    void setBody(const std::string &body)
    {
        body_ = body;
    }

    void setCloseConnection(bool close)
    {
        closeConnection_ = close;
    }

    void useHttp10()
    {
        version_ = "HTTP/1.0";
    }

    bool closeConnection() const
    {
        return closeConnection_;
    }

    using EventSink = std::function<bool(std::string, bool)>;
    void setEventSink(EventSink sink)
    {
        sink_ = std::move(sink);
    }
    void setStreamCancellation(std::function<bool()> cancelled)
    {
        cancelled_ = std::move(cancelled);
    }
    bool eventStreamCancelled() const
    {
        return cancelled_ && cancelled_();
    }
    bool startEventStream();
    bool sendEvent(const std::string &event, const std::string &data) const;
    void finishEventStream() const;
    bool eventStreamStarted() const
    {
        return streamStarted_;
    }

    // 将响应数据转换成HTTP报文
    void appendToBuffer(muduo::net::Buffer *output, bool headersOnly = false) const;

private:
    void appendStatusAndHeaders(muduo::net::Buffer *output) const;

    EventSink sink_;
    std::function<bool()> cancelled_;
    bool streamStarted_ = false;
    std::string version_ = "HTTP/1.1";
    HttpStatusCode statusCode_ = k200Ok;
    std::string statusMessage_;
    std::map<std::string, std::string> headers_;
    std::string body_;
    std::vector<std::string> setCookies_;
    bool closeConnection_ = true;
};
} // namespace http
