#include "middleware/MiddlewareChain.h"

#include <cassert>
#include <iostream>
#include <memory>
#include <stdexcept>
#include <string>
#include <vector>

using namespace http;
using namespace http::middleware;

class TraceMiddleware : public Middleware
{
public:
    TraceMiddleware(const std::string &name, std::vector<std::string> &trace, bool allow)
        : name_(name), trace_(trace), allow_(allow)
    {
    }

    bool before(HttpRequest &, HttpResponse &response) override
    {
        trace_.push_back(name_ + ".before");
        if (!allow_)
        {
            response.setStatusCode(HttpResponse::k401Unauthorized);
            response.setStatusMessage("Unauthorized");
            response.setBody("Unauthorized\n");
            return false;
        }
        return true;
    }

    void after(const HttpRequest &, HttpResponse &) override
    {
        trace_.push_back(name_ + ".after");
    }

private:
    std::string name_;
    std::vector<std::string> &trace_;
    bool allow_;
};

class ThrowingMiddleware : public Middleware
{
public:
    ThrowingMiddleware(
        const std::string &name, std::vector<std::string> &trace, bool throwBefore, bool throwAfter
    )
        : name_(name), trace_(trace), throwBefore_(throwBefore), throwAfter_(throwAfter)
    {
    }

    bool before(HttpRequest &, HttpResponse &) override
    {
        trace_.push_back(name_ + ".before");
        if (throwBefore_)
        {
            throw std::runtime_error("before failed");
        }
        return true;
    }

    void after(const HttpRequest &, HttpResponse &) override
    {
        trace_.push_back(name_ + ".after");
        if (throwAfter_)
        {
            throw std::runtime_error("after failed");
        }
    }

private:
    std::string name_;
    std::vector<std::string> &trace_;

    bool throwBefore_;
    bool throwAfter_;
};

void testNormal()
{
    std::vector<std::string> trace;
    MiddlewareChain chain;
    chain.addMiddleware(std::make_shared<TraceMiddleware>("Logging", trace, true));
    chain.addMiddleware(std::make_shared<TraceMiddleware>("Auth", trace, true));
    HttpRequest request;
    request.setMethod(HttpRequest::kGet);
    request.setPath("/users/100");
    HttpResponse response;
    chain.execute(
        request,
        response,
        [&](const HttpRequest &, HttpResponse &resp)
        {
            trace.push_back("Handler");
            resp.setBody("User ID: 100\n");
        }
    );
    std::vector<std::string> expected = {
        "Logging.before", "Auth.before", "Handler", "Auth.after", "Logging.after"
    };
    assert(trace == expected);
    for (const auto &event : trace)
    {
        std::cout << event << '\n';
    }
}

void testShortCircuit() // 短路测试
{
    std::vector<std::string> trace;
    MiddlewareChain chain;
    chain.addMiddleware(std::make_shared<TraceMiddleware>("Logging", trace, true));
    chain.addMiddleware(std::make_shared<TraceMiddleware>("Auth", trace, false)); // 看这里
    HttpRequest request;
    request.setMethod(HttpRequest::kGet);
    request.setPath("/users/100");
    HttpResponse response;
    chain.execute(
        request, response, [&](const HttpRequest &, HttpResponse &) { trace.push_back("Handler"); }
    );
    std::vector<std::string> expected = {
        "Logging.before", "Auth.before", "Auth.after", "Logging.after"
    };
    assert(trace == expected);
    for (const auto &event : trace)
    {
        std::cout << event << '\n';
    }
}

void testHandlerException()
{
    std::vector<std::string> trace;
    MiddlewareChain chain;
    chain.addMiddleware(std::make_shared<TraceMiddleware>("Logging", trace, true));
    chain.addMiddleware(std::make_shared<TraceMiddleware>("Auth", trace, true));
    HttpRequest request;
    HttpResponse response;
    bool caught = false;
    try
    {
        chain.execute(
            request,
            response,
            [&](const HttpRequest &, HttpResponse &)
            {
                trace.push_back("Handler");
                throw std::runtime_error("handler failed");
            }
        );
    }
    catch (const std::runtime_error &e)
    {
        caught = std::string(e.what()) == "handler failed";
    }
    std::vector<std::string> expected = {
        "Logging.before", "Auth.before", "Handler", "Auth.after", "Logging.after"
    };
    assert(caught);
    assert(trace == expected);
}

void testBeforeException()
{
    std::vector<std::string> trace;
    MiddlewareChain chain;
    chain.addMiddleware(std::make_shared<TraceMiddleware>("Logging", trace, true));
    chain.addMiddleware(std::make_shared<ThrowingMiddleware>("Auth", trace, true, false));
    chain.addMiddleware(std::make_shared<TraceMiddleware>("Cors", trace, true));
    HttpRequest request;
    HttpResponse response;
    bool caught = false;
    try
    {
        chain.execute(
            request,
            response,
            [&](const HttpRequest &, HttpResponse &) { trace.push_back("Handler"); }
        );
    }
    catch (const std::runtime_error &e)
    {
        caught = std::string(e.what()) == "before failed";
    }
    std::vector<std::string> expected = {"Logging.before", "Auth.before", "Logging.after"};
    assert(caught);
    assert(trace == expected);
}

void testAfterException()
{
    std::vector<std::string> trace;
    MiddlewareChain chain;
    chain.addMiddleware(std::make_shared<TraceMiddleware>("Logging", trace, true));
    chain.addMiddleware(std::make_shared<ThrowingMiddleware>("Auth", trace, false, true));
    HttpRequest request;
    HttpResponse response;
    bool caught = false;
    try
    {
        chain.execute(
            request,
            response,
            [&](const HttpRequest &, HttpResponse &) { trace.push_back("Handler"); }
        );
    }
    catch (const std::runtime_error &e)
    {
        caught = std::string(e.what()) == "after failed";
    }
    std::vector<std::string> expected = {
        "Logging.before", "Auth.before", "Handler", "Auth.after", "Logging.after"
    };
    assert(caught);
    assert(trace == expected);
}

void testErrorHandlerException()
{
    std::vector<std::string> trace;
    MiddlewareChain chain;

    // true 表示允许通过，不抛异常
    chain.addMiddleware(std::make_shared<TraceMiddleware>("Logging", trace, true));

    // false：before 不抛异常
    // true：after 抛异常
    chain.addMiddleware(std::make_shared<ThrowingMiddleware>("Auth", trace, false, true));
    HttpRequest request;
    HttpResponse response;
    bool caughtOriginal = false;
    try
    {
        chain.execute(
            request,
            response,
            // 业务 Handler：故意抛出第一个异常
            [&](const HttpRequest &, HttpResponse &)
            {
                trace.push_back("Handler");
                throw std::runtime_error("original failure");
            },
            // 错误处理回调：也故意抛异常
            [&](std::exception_ptr, HttpResponse &)
            {
                trace.push_back("onError");
                throw std::runtime_error("error handler failed");
            }
        );
    }
    catch (const std::runtime_error &e)
    {
        caughtOriginal = std::string(e.what()) == "original failure";
    }
    std::vector<std::string> expected = {
        "Logging.before", "Auth.before", "Handler", "onError", "Auth.after", "Logging.after"
    };
    assert(caughtOriginal);
    assert(trace == expected);
}

int main()
{
    testNormal();                // before 正序、after 逆序
    testShortCircuit();          // before 返回 false 后跳过 Handler
    testHandlerException();      // Handler 抛异常，仍执行收尾
    testBeforeException();       // before 抛异常，不错误调用自己的 after
    testAfterException();        //	一个 after 抛异常，不阻断剩余收尾
    testErrorHandlerException(); // onError 最多调用一次，原始异常不被覆盖
    std::cout << "All middleware tests passed!\n";
    return 0;
}
