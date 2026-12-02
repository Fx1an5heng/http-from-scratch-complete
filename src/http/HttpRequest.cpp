#include "http/HttpRequest.h"
#include "http/HttpField.h"

#include <utility>

namespace http
{
bool HttpRequest::addHeader(const std::string &key, const std::string &value)
{
    if (!field::validName(key) || !field::validValue(value))
    {
        return false;
    }
    std::string name = field::lowerName(key);
    auto it = headers_.find(name);
    if (it == headers_.end())
    {
        headers_.emplace(std::move(name), value);
        return true;
    }
    if (name == "accept" || name == "accept-encoding" || name == "accept-language" ||
        name == "cache-control" || name == "connection")
    {
        it->second += ", ";
        it->second += value;
        return true;
    }
    return false;
}

std::string HttpRequest::getHeader(const std::string &key) const
{
    auto it = headers_.find(field::lowerName(key));
    return it == headers_.end() ? "" : it->second;
}

bool HttpRequest::hasHeader(const std::string &key) const
{
    return headers_.find(field::lowerName(key)) != headers_.end();
}

bool HttpRequest::setMethod(const char *start, const char *end)
{
    // 从字符区间提取请求方法
    std::string method(start, end);
    if (method == "GET")
    {
        method_ = kGet;
    }
    else if (method == "POST")
    {
        method_ = kPost;
    }
    else if (method == "HEAD")
    {
        method_ = kHead;
    }
    else if (method == "OPTIONS")
    {
        method_ = kOptions;
    }
    else if (method == "PATCH")
    {
        method_ = kPatch;
    }
    else if (method == "DELETE")
    {
        method_ = kDelete;
    }
    else
    {
        method_ = kInvalid;
    }
    return method_ != kInvalid;
}

void HttpRequest::setQueryParameters(const char *begin, const char *end)
{
    std::string query(begin, end);
    std::size_t pos = 0;
    while (pos < query.size())
    {
        // 寻找下一个 &
        std::size_t next = query.find('&', pos);

        // 截取一组 key=value
        std::string part =
            query.substr(pos, next == std::string::npos ? std::string::npos : next - pos);
        if (!part.empty())
        {
            // 寻找等号
            std::size_t equal = part.find('=');
            if (equal != std::string::npos)
            {
                std::string key = part.substr(0, equal);
                std::string value = part.substr(equal + 1);
                queryParameters_[key] = value;
            }
            else
            {
                queryParameters_[part] = "";
            }
        }
        if (next == std::string::npos)
            break;
        pos = next + 1;
    }
}
} // namespace http
