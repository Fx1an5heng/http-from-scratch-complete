#pragma once

#include "http/HttpRequest.h"
#include "http/HttpResponse.h"
#include "http/SslConfig.h"
#include "middleware/MiddlewareChain.h"
#include "router/Router.h"
#include "session/SessionManager.h"

#include <muduo/base/ThreadPool.h>
#include <muduo/base/Timestamp.h>
#include <muduo/net/Buffer.h>
#include <muduo/net/TcpConnection.h>

#include <atomic>
#include <condition_variable>
#include <cstddef>
#include <cstdint>
#include <functional>
#include <memory>
#include <mutex>
#include <stdexcept>
#include <string>
#include <string_view>
#include <utility>

namespace http
{
class HttpTcpListener;
class SslContext;

class HttpServer
{
public:
    using HttpCallback = std::function<void(const HttpRequest &, HttpResponse *)>;

    HttpServer(
        muduo::net::EventLoop *loop,
        const muduo::net::InetAddress &listenAddr,
        const std::string &name
    );

    ~HttpServer();

    // Router 未命中时调用，需在 start 前注册。
    void setHttpCallback(const HttpCallback &cb)
    {
        ensureConfigurable();
        httpCallback_ = cb;
    }

    void setSslConfig(const SslConfig &config);

    void setIoThreadCount(std::size_t count);

    void setWorkerThreadCount(std::size_t count);

    void setMaxInFlightTasks(std::size_t limit);

    void setMaxConnections(std::size_t limit);

    std::size_t inFlightTasks() const;
    std::string metrics() const;

    void start();

    void beginShutdown();
    void stopAccepting();
    void closeConnections();
    bool hasConnections() const;

    // Called by the owning EventLoop after all workers have completed.
    bool hasPendingWrites() const;

    bool Get(const std::string &path, const HttpCallback &cb)
    {
        ensureConfigurable();
        return router_.registerCallback(HttpRequest::kGet, path, cb);
    }

    bool Get(const std::string &path, const router::Router::HandlerPtr &handler)
    {
        ensureConfigurable();
        return router_.registerHandler(HttpRequest::kGet, path, handler);
    }

    bool Post(const std::string &path, const HttpCallback &cb)
    {
        ensureConfigurable();
        return router_.registerCallback(HttpRequest::kPost, path, cb);
    }

    bool Post(const std::string &path, const router::Router::HandlerPtr &handler)
    {
        ensureConfigurable();
        return router_.registerHandler(HttpRequest::kPost, path, handler);
    }

    bool addDynamicRoute(
        HttpRequest::Method method, const std::string &pattern, const HttpCallback &callback
    )
    {
        ensureConfigurable();
        return router_.registerDynamicCallback(method, pattern, callback);
    }

    bool addDynamicRoute(
        HttpRequest::Method method,
        const std::string &pattern,
        const router::Router::HandlerPtr &handler
    )
    {
        ensureConfigurable();
        return router_.registerDynamicHandler(method, pattern, handler);
    }

    bool addMiddleware(std::shared_ptr<middleware::Middleware> middleware)
    {
        ensureConfigurable();
        return middlewareChain_.addMiddleware(std::move(middleware));
    }

    void setSessionManager(std::unique_ptr<session::SessionManager> manager)
    {
        ensureConfigurable();
        if (!manager)
        {
            throw std::invalid_argument("SessionManager cannot be null");
        }
        if (sessionManager_)
        {
            throw std::logic_error("SessionManager already configured");
        }
        sessionManager_ = std::move(manager);
    }

    session::SessionManager *getSessionManager() const noexcept
    {
        return sessionManager_.get();
    }

private:
    void ensureConfigurable() const;
    void onConnection(const muduo::net::TcpConnectionPtr &conn);

    void onSocketMessage(const muduo::net::TcpConnectionPtr &conn, muduo::net::Buffer &wire);
    void onMessage(const muduo::net::TcpConnectionPtr &conn, muduo::net::Buffer *buf);
    bool sendBytes(const muduo::net::TcpConnectionPtr &conn, std::string_view bytes);
    void closeSocket(const muduo::net::TcpConnectionPtr &conn);

    void
    queueForConnection(const muduo::net::TcpConnectionPtr &conn, std::function<void()> callback);
    void updatePendingWrite(const muduo::net::TcpConnectionPtr &conn);

    void sendHttpResponse(
        const muduo::net::TcpConnectionPtr &conn,
        const HttpResponse &response,
        bool headersOnly = false
    );

    void handleRequest(HttpRequest &request, HttpResponse *response);

    void processRequestOnWorker(
        muduo::net::TcpConnectionPtr conn,
        HttpRequest request,
        std::shared_ptr<std::atomic_bool> disconnected,
        bool keepAlive
    );

    void sendWorkerResponse(
        const muduo::net::TcpConnectionPtr &conn, HttpResponse &response, bool headersOnly
    );

    void armReceiveTimer(const muduo::net::TcpConnectionPtr &conn);

    void rejectReceiveTimeout(const muduo::net::TcpConnectionPtr &conn);

    void sendRequestError(
        const muduo::net::TcpConnectionPtr &conn,
        HttpResponse::HttpStatusCode status,
        const char *reason,
        const HttpRequest *request = nullptr
    );

    void onWorkerTaskFinished() noexcept;

    muduo::net::EventLoop *loop_;

    middleware::MiddlewareChain middlewareChain_;

    HttpCallback httpCallback_;

    std::unique_ptr<session::SessionManager> sessionManager_;

    router::Router router_;

    mutable std::mutex workerMutex_;
    std::condition_variable workersDrained_;
    bool started_ = false;
    std::atomic_bool stopping_{false};
    std::size_t ioThreadCount_ = 1;
    std::size_t workerThreadCount_ = 2;
    std::size_t maxInFlightTasks_ = 64;
    std::size_t maxConnections_ = 512;
    std::size_t inFlightTasks_ = 0;

    const std::string requestIdPrefix_ =
        std::to_string(muduo::Timestamp::now().microSecondsSinceEpoch()) + '-';
    std::atomic<std::uint64_t> requestCount_{0};
    std::atomic<std::uint64_t> workerCount_{0};
    std::atomic<std::uint64_t> rejectedCount_{0};
    std::atomic<std::uint64_t> errorCount_{0};
    std::atomic_size_t pendingIoCallbacks_{0};
    std::atomic_size_t connectionsWithPendingWrites_{0};
    std::unique_ptr<SslContext> sslContext_;
    std::unique_ptr<HttpTcpListener> listener_;
    muduo::ThreadPool workers_{"HttpWorkers"};
};
} // namespace http
