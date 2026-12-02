#include "router/Router.h"

#include <unordered_set>

namespace http::router
{
namespace
{
bool matchDynamicPath(
    const std::string &pattern,
    const std::string &actual,
    std::unordered_map<std::string, std::string> &params
)
{
    if (pattern.empty() || actual.empty() || pattern.front() != '/' || actual.front() != '/')
    {
        return false;
    }
    std::size_t p = 1;
    std::size_t a = 1;
    while (true)
    {
        auto pSlash = pattern.find('/', p);
        auto aSlash = actual.find('/', a);
        std::string pPart =
            pattern.substr(p, pSlash == std::string::npos ? std::string::npos : pSlash - p);
        std::string aPart =
            actual.substr(a, aSlash == std::string::npos ? std::string::npos : aSlash - a);

        // 动态参数段
        if (!pPart.empty() && pPart.front() == ':') // 所谓的匹配其实也可能匹配到users/:name
        {
            if (pPart.size() == 1 || aPart.empty())
            {
                return false;
            }
            params[pPart.substr(1)] = aPart;
        }
        // 固定路径段
        else if (pPart != aPart)
        {
            return false;
        }

        // 两边必须同时到达最后一段
        if ((pSlash == std::string::npos) != (aSlash == std::string::npos))
        {
            return false;
        }
        if (pSlash == std::string::npos)
        {
            return true;
        }
        p = pSlash + 1;
        a = aSlash + 1;
    }
}

std::string dynamicShape(const std::string &pattern)
{
    if (pattern.empty() || pattern.front() != '/')
    {
        return {};
    }
    std::unordered_set<std::string> parameters;
    std::string shape;
    std::size_t pos = 1;
    while (pos <= pattern.size())
    {
        const auto slash = pattern.find('/', pos);
        const auto part = pattern.substr(pos, slash == std::string::npos ? slash : slash - pos);
        if (part.empty())
        {
            return {};
        }
        shape += '/';
        if (part.front() == ':')
        {
            if (part.size() == 1 || !parameters.insert(part.substr(1)).second)
            {
                return {};
            }
            shape += ':';
        }
        else
        {
            shape += part;
        }
        if (slash == std::string::npos)
        {
            break;
        }
        pos = slash + 1;
    }
    return parameters.empty() ? std::string{} : shape;
}
} // namespace

bool Router::registerCallback(
    HttpRequest::Method method, const std::string &path, const Handler &callback
)
{
    if (method == HttpRequest::kInvalid || path.empty() || path.front() != '/' || !callback)
    {
        return false;
    }
    RouteKey key{method, path};
    auto [it, inserted] = routes_.emplace(key, callback); // 能拒绝重复注册
    return inserted;
}

bool Router::registerHandler(
    HttpRequest::Method method, const std::string &path, const HandlerPtr &handler
)
{
    if (!handler)
    {
        return false;
    }
    return registerCallback(
        method,
        path,
        [handler](const HttpRequest &req, HttpResponse *resp) { handler->handle(req, resp); }
    );
}

bool Router::route(const HttpRequest &request, HttpResponse *response) const
{
    auto copy = request;
    return routeInPlace(copy, response);
}

bool Router::routeInPlace(HttpRequest &request, HttpResponse *response) const
{
    if (response == nullptr)
    {
        return false;
    }
    if (routeForMethod(request, response, request.method()))
    {
        return true;
    }
    return request.method() == HttpRequest::kHead &&
        routeForMethod(request, response, HttpRequest::kGet);
}

bool Router::routeForMethod(
    HttpRequest &request, HttpResponse *response, HttpRequest::Method method
) const
{
    // 同一种方法内，静态路由优先。
    RouteKey key{method, request.path()};
    auto it = routes_.find(key);
    if (it != routes_.end())
    {
        it->second(request, response);
        return true;
    }

    // 静态匹配失败后尝试动态路由
    for (const auto &route : dynamicRoutes_)
    {
        if (route.method != method)
        {
            continue;
        }
        std::unordered_map<std::string, std::string> params;
        if (!matchDynamicPath(route.pattern, request.path(), params))
        {
            continue;
        }
        for (const auto &[name, value] : params)
        {
            request.setPathParameters(name, value);
        }
        route.handler(request, response);
        return true;
    }
    return false;
}

bool Router::registerDynamicCallback(
    HttpRequest::Method method, const std::string &pattern, const Handler &callback
)
{
    // 1. 注册参数合法性检查
    const auto shape = dynamicShape(pattern);
    if (method == HttpRequest::kInvalid || !callback || shape.empty())
    {
        return false;
    }

    // 2. 检查是否重复注册
    for (const auto &route : dynamicRoutes_)
    {
        if (route.method == method && dynamicShape(route.pattern) == shape)
        {
            return false;
        }
    }

    // 3. 真正保存路由
    dynamicRoutes_.push_back(DynamicRoute{method, pattern, callback});
    return true;
}

bool Router::registerDynamicHandler(
    HttpRequest::Method method, const std::string &pattern, const HandlerPtr &handler
)
{
    if (!handler)
    {
        return false;
    }
    return registerDynamicCallback(
        method,
        pattern,
        [handler](const HttpRequest &req, HttpResponse *resp) { handler->handle(req, resp); }
    );
}
} // namespace http::router
