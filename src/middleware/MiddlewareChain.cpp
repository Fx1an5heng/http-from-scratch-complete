#include "middleware/MiddlewareChain.h"

#include <exception>
#include <iostream>
#include <stdexcept>
#include <utility>

namespace http::middleware
{
bool MiddlewareChain::addMiddleware(std::shared_ptr<Middleware> middleware)
{
    if (!middleware)
    {
        return false;
    }
    middlewares_.push_back(std::move(middleware));
    return true;
}

void MiddlewareChain::execute(
    HttpRequest &request,
    HttpResponse &response,
    const Handler &handler,
    const ErrorHandler &onError
) const
{
    if (!handler)
    {
        throw std::invalid_argument("MiddlewareChain: empty handler");
    }
    std::size_t entered = 0;
    bool continueRequest = true;
    std::exception_ptr firstError;

    // 统一记录异常，并通知外部错误处理器
    auto reportError = [&](std::exception_ptr error)
    {
        // 已有原始异常，不让后续异常覆盖它
        if (firstError) // 可以保证onError不重复执行
        {
            std::cerr << "[MiddlewareChain] additional cleanup error\n";
            return;
        }

        // 保存第一次出现的异常
        firstError = error;
        if (!onError)
        {
            return;
        }

        // 错误处理器自身也可能失败，必须保护
        try
        {
            onError(error, response);
        }
        catch (const std::exception &e)
        {
            std::cerr << "[MiddlewareChain] onError failed: " << e.what() << '\n';
        }
        catch (...)
        {
            std::cerr << "[MiddlewareChain] unknown onError failure\n";
        }
    };

    // 第一阶段：执行前置中间件和业务 Handler
    try
    {
        for (const auto &middleware : middlewares_)
        {
            bool allowed = middleware->before(request, response);
            ++entered;
            if (!allowed)
            {
                continueRequest = false;
                break;
            }
        }
        if (continueRequest)
        {
            handler(request, response);
        }
    }
    catch (...)
    {
        reportError(std::current_exception());
    }

    // 第二阶段：逆序收尾
    while (entered > 0)
    {
        --entered;
        try
        {
            middlewares_[entered]->after(request, response);
        }
        catch (...)
        {
            reportError(std::current_exception());
        }
    }

    // 第三阶段：把最初的异常交给调用方
    if (firstError)
    {
        std::rethrow_exception(firstError);
    }
}
} // namespace http::middleware
