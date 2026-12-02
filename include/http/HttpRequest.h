#pragma once

#include <cstddef>
#include <map>
#include <string>
#include <unordered_map>
#include <utility>

namespace http
{
class HttpRequest
{
public:
    enum Method
    {
        kInvalid,
        kGet,
        kPost,
        kHead,
        kOptions,
        kPatch,
        kDelete
    };

    bool setMethod(const char *start, const char *end);

    void setMethod(Method method)
    {
        method_ = method;
    }

    Method method() const
    {
        return method_;
    }

    void setPath(const std::string &path)
    {
        path_ = path;
    }

    // 1. 从字符区间设置路径
    void setPath(const char *begin, const char *end)
    {
        path_.assign(begin, end);
    }

    // 2. 查询参数
    void setQueryParameters(const char *begin, const char *end);

    std::string getQueryParameters(const std::string &key) const
    {
        auto it = queryParameters_.find(key);
        if (it != queryParameters_.end())
            return it->second;
        return "";
    }

    // 3. 路径参数（供后续 Router 使用）
    void setPathParameters(const std::string &key, const std::string &value)
    {
        pathParameters_[key] = value;
    }

    std::string getPathParameters(const std::string &key) const
    {
        auto it = pathParameters_.find(key);
        if (it != pathParameters_.end())
            return it->second;
        return "";
    }

    // 4. 请求体
    void setBody(std::string body)
    {
        body_ = std::move(body);
    }

    const std::string &getBody() const
    {
        return body_;
    }

    // 5. 请求体声明长度
    void setContentLength(std::size_t length)
    {
        contentLength_ = length;
    }

    std::size_t contentLength() const
    {
        return contentLength_;
    }

    const std::string &path() const
    {
        return path_;
    }

    void setVersion(const std::string &version)
    {
        version_ = version;
    }

    const std::string &version() const
    {
        return version_;
    }

    bool addHeader(const std::string &key, const std::string &value);

    std::string getHeader(const std::string &key) const;

    bool hasHeader(const std::string &key) const;
    void setRequestId(std::string id)
    {
        requestId_ = std::move(id);
    }
    const std::string &requestId() const
    {
        return requestId_;
    }
    void setPeerAddress(std::string address)
    {
        peerAddress_ = std::move(address);
    }
    const std::string &peerAddress() const
    {
        return peerAddress_;
    }

private:
    Method method_ = kInvalid;
    std::string path_;
    std::string peerAddress_;
    std::string requestId_;
    std::string version_ = "Unknown";
    std::map<std::string, std::string> headers_;
    std::string body_;

    std::unordered_map<std::string, std::string> queryParameters_;

    std::unordered_map<std::string, std::string> pathParameters_;

    std::size_t contentLength_ = 0;
};
} // namespace http
