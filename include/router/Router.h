#pragma once

#include "http/HttpRequest.h"
#include "http/HttpResponse.h"
#include "router/RouterHandler.h"

#include <cstddef>
#include <functional>
#include <memory>
#include <string>
#include <unordered_map>
#include <vector>

namespace http::router
{
class Router
{
public:
    using Handler = std::function<void(const HttpRequest &, HttpResponse *)>;
    using HandlerPtr = std::shared_ptr<RouterHandler>;

    // 注册路由，返回是否插入成功
    bool
    registerCallback(HttpRequest::Method method, const std::string &path, const Handler &callback);

    // 根据请求匹配并调用对应Handler
    bool route(const HttpRequest &request, HttpResponse *response) const;
    bool routeInPlace(HttpRequest &request, HttpResponse *response) const;

    bool registerDynamicCallback(
        HttpRequest::Method method, const std::string &pattern, const Handler &callback
    );

    // 注册对象式静态路由
    bool
    registerHandler(HttpRequest::Method method, const std::string &path, const HandlerPtr &handler);

    // 注册对象式动态路由
    bool registerDynamicHandler(
        HttpRequest::Method method, const std::string &pattern, const HandlerPtr &handler
    );

private:
    bool
    routeForMethod(HttpRequest &request, HttpResponse *response, HttpRequest::Method method) const;

    struct RouteKey
    {
        HttpRequest::Method method;
        std::string path;

        bool operator==(const RouteKey &other) const
        {
            return method == other.method && path == other.path;
        }
    };

    struct RouteKeyHash
    {
        std::size_t operator()(const RouteKey &key) const
        {
            std::size_t h1 = std::hash<int>{}(static_cast<int>(key.method));
            std::size_t h2 = std::hash<std::string>{}(key.path);
            return h1 * 31 + h2;
        }
    };

    struct DynamicRoute
    {
        HttpRequest::Method method;
        std::string pattern;
        Handler handler;
    };

    std::unordered_map<RouteKey, Handler, RouteKeyHash> routes_;

    std::vector<DynamicRoute> dynamicRoutes_; // 动态路由
};
} // namespace http::router
