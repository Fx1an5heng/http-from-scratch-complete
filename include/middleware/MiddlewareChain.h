#pragma once

#include "middleware/Middleware.h"

#include <exception>
#include <functional>
#include <memory>
#include <vector>

namespace http::middleware
{
class MiddlewareChain
{
public:
    using ErrorHandler = std::function<void(std::exception_ptr, HttpResponse &)>;
    using Handler = std::function<void(const HttpRequest &, HttpResponse &)>;

    bool addMiddleware(const std::shared_ptr<Middleware> middleware);

    void execute(
        HttpRequest &request,
        HttpResponse &response,
        const Handler &handler,
        const ErrorHandler &onError = {}
    ) const;

private:
    std::vector<std::shared_ptr<Middleware>> middlewares_;
};
} // namespace http::middleware
