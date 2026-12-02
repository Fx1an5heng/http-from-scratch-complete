#include "http/HttpServer.h"
#include "HttpTcpListener.h"
#include "SslConnection.h"
#include "SslContext.h"
#include "http/HttpContext.h"
#include "http/HttpField.h"

#include <muduo/base/Logging.h>
#include <muduo/net/EventLoop.h>
#include <muduo/net/TcpConnection.h>
#include <muduo/net/TimerId.h>

#include <boost/any.hpp>
#include <chrono>
#include <exception>
#include <functional>
#include <iostream>
#include <limits>
#include <memory>
#include <optional>
#include <stdexcept>
#include <string_view>
#include <utility>

namespace http
{
namespace
{
void addTlsSecurityHeaders(HttpResponse &response)
{
    response.addHeader("Strict-Transport-Security", "max-age=31536000");
    response.addHeader("X-Content-Type-Options", "nosniff");
    response.addHeader("Referrer-Policy", "same-origin");
}

void setInternalServerError(
    HttpResponse &response, const std::string &requestId = {}, bool tls = false
)
{
    if (response.eventStreamStarted())
    {
        response.sendEvent("error", R"({"error":"Internal Server Error"})");
        return;
    }
    HttpResponse error;
    error.setStatusCode(HttpResponse::k500InternalServerError);
    error.setStatusMessage("Internal Server Error");
    if (!requestId.empty())
    {
        error.addHeader("X-Request-ID", requestId);
    }
    if (tls)
    {
        addTlsSecurityHeaders(error);
    }
    error.setContentType("text/plain");
    error.setBody("Internal Server Error\n");
    response = std::move(error);
}

using Clock = std::chrono::steady_clock;

constexpr auto kReceiveTimeout = std::chrono::seconds{10};
constexpr auto kMaxPipelineBytes = HttpContext::kMaxRequestLineBytes +
    HttpContext::kMaxHeaderBytes + HttpContext::kMaxBodyBytes + HttpContext::kMaxChunkMetadataBytes;

bool reusable(const HttpRequest &request)
{
    bool explicitKeepAlive = false;
    const auto header = field::lowerName(request.getHeader("Connection"));
    std::string_view input(header);
    while (!input.empty())
    {
        const auto comma = input.find(',');
        auto part = input.substr(0, comma);
        const auto first = part.find_first_not_of(" \t");
        if (first != std::string_view::npos)
        {
            part = part.substr(first, part.find_last_not_of(" \t") - first + 1);
            if (part == "close")
            {
                return false;
            }
            if (part == "keep-alive")
            {
                explicitKeepAlive = true;
            }
        }
        if (comma == std::string_view::npos)
        {
            break;
        }
        input.remove_prefix(comma + 1);
    }
    return request.version() == "HTTP/1.1" || explicitKeepAlive;
}

struct ConnectionState
{
    HttpContext http;
    std::shared_ptr<SslConnection> tls;
    std::shared_ptr<std::atomic_bool> disconnected = std::make_shared<std::atomic_bool>(false);

    Clock::time_point deadline{};

    std::optional<muduo::net::TimerId> receiveTimer;
    unsigned completed = 0;
    bool bufferPipeline = false;
    bool pendingWrite = false;

    muduo::net::Buffer *requestBuffer(const muduo::net::TcpConnectionPtr &conn)
    {
        return tls ? &tls->input() : conn->inputBuffer();
    }
};

ConnectionState *getConnectionState(const muduo::net::TcpConnectionPtr &conn)
{
    return boost::any_cast<ConnectionState>(conn->getMutableContext());
}

void cancelReceiveTimer(const muduo::net::TcpConnectionPtr &conn, ConnectionState &state)
{
    if (state.receiveTimer)
    {
        conn->getLoop()->cancel(*state.receiveTimer);
        state.receiveTimer.reset();
    }
}
} // namespace

HttpServer::HttpServer(
    muduo::net::EventLoop *loop, const muduo::net::InetAddress &listenAddr, const std::string &name
)
    : loop_(loop), listener_(std::make_unique<HttpTcpListener>(loop, listenAddr, name))
{
}

HttpServer::~HttpServer()
{
    beginShutdown();
    {
        // 等已接纳的任务交回 I/O，再让监听器关闭连接、join I/O 线程。
        std::unique_lock<std::mutex> lock(workerMutex_);
        workersDrained_.wait(lock, [this] { return inFlightTasks_ == 0; });
    }
    listener_.reset();
}

void HttpServer::beginShutdown()
{
    loop_->assertInLoopThread();
    std::lock_guard<std::mutex> lock(workerMutex_);
    stopping_.store(true);
}

void HttpServer::stopAccepting()
{
    listener_->stopAccepting();
}

void HttpServer::closeConnections()
{
    listener_->closeConnections();
}

bool HttpServer::hasConnections() const
{
    return listener_->connectionCount() != 0;
}

bool HttpServer::hasPendingWrites() const
{
    loop_->assertInLoopThread();
    return pendingIoCallbacks_.load() != 0 || connectionsWithPendingWrites_.load() != 0;
}

void HttpServer::ensureConfigurable() const
{
    loop_->assertInLoopThread();
    if (started_ || stopping_.load())
    {
        throw std::logic_error("HTTP server configuration is frozen");
    }
}

void HttpServer::setSslConfig(const SslConfig &config)
{
    ensureConfigurable();
    sslContext_ = std::make_unique<SslContext>(config);
}

void HttpServer::onConnection(const muduo::net::TcpConnectionPtr &conn)
{
    conn->getLoop()->assertInLoopThread();
    if (conn->connected())
    {
        ConnectionState state;
        if (sslContext_)
        {
            try
            {
                state.tls = std::make_shared<SslConnection>(*sslContext_);
            }
            catch (const std::exception &)
            {
                LOG_WARN << "Unable to create TLS connection";
                conn->forceClose();
                return;
            }
        }
        state.deadline = Clock::now() + kReceiveTimeout;
        conn->setContext(state);
        if (stopping_.load())
        {
            if (sslContext_)
            {
                conn->forceClose();
            }
            else
            {
                sendRequestError(conn, HttpResponse::k503ServiceUnavailable, "Service Unavailable");
            }
            return;
        }
        armReceiveTimer(conn);
        return;
    }
    auto *state = getConnectionState(conn);
    if (!state)
    {
        return;
    }
    state->disconnected->store(true, std::memory_order_relaxed);
    state->http.markFinished();
    cancelReceiveTimer(conn, *state);
    updatePendingWrite(conn);
}

void HttpServer::updatePendingWrite(const muduo::net::TcpConnectionPtr &conn)
{
    conn->getLoop()->assertInLoopThread();
    auto *state = getConnectionState(conn);
    if (!state)
    {
        return;
    }

    // 延迟关闭阶段仍可能有未写完的正文。连接回调负责在真正关闭时清计数。
    const bool pending = conn->outputBuffer()->readableBytes() != 0 &&
        !state->disconnected->load(std::memory_order_relaxed);
    if (pending == state->pendingWrite)
    {
        return;
    }
    state->pendingWrite = pending;
    if (pending)
    {
        ++connectionsWithPendingWrites_;
    }
    else
    {
        --connectionsWithPendingWrites_;
    }
}

void HttpServer::queueForConnection(
    const muduo::net::TcpConnectionPtr &conn, std::function<void()> callback
)
{
    ++pendingIoCallbacks_;
    try
    {
        conn->getLoop()->queueInLoop(
            [this, callback = std::move(callback)]
            {
                struct Done
                {
                    std::atomic_size_t &pending;
                    ~Done()
                    {
                        --pending;
                    }
                } done{pendingIoCallbacks_};
                callback();
            }
        );
    }
    catch (...)
    {
        --pendingIoCallbacks_;
        throw;
    }
}

void HttpServer::onSocketMessage(const muduo::net::TcpConnectionPtr &conn, muduo::net::Buffer &wire)
{
    auto *state = getConnectionState(conn);
    if (!state || !state->tls)
    {
        onMessage(conn, &wire);
        return;
    }
    if (state->disconnected->load(std::memory_order_relaxed) ||
        !state->tls->receive(*conn, wire, kMaxPipelineBytes))
    {
        wire.retrieveAll();
        state->disconnected->store(true, std::memory_order_relaxed);
        conn->forceClose();
        return;
    }
    updatePendingWrite(conn);
    auto *plain = state->requestBuffer(conn);
    if (conn->connected() && plain->readableBytes())
    {
        onMessage(conn, plain);
    }
    else if (state->tls->peerClosed())
    {
        state->disconnected->store(true, std::memory_order_relaxed);
    }
}

bool HttpServer::sendBytes(const muduo::net::TcpConnectionPtr &conn, std::string_view bytes)
{
    auto *state = getConnectionState(conn);
    if (state && state->tls)
    {
        if (!state->tls->send(*conn, bytes))
        {
            state->disconnected->store(true, std::memory_order_relaxed);
            conn->forceClose();
            return false;
        }
    }
    else
    {
        conn->send(bytes.data(), static_cast<int>(bytes.size()));
    }
    updatePendingWrite(conn);
    return true;
}

void HttpServer::closeSocket(const muduo::net::TcpConnectionPtr &conn)
{
    auto *state = getConnectionState(conn);
    if (state && state->tls)
    {
        state->tls->close(*conn);
    }
    else
    {
        conn->shutdown();
        conn->forceCloseWithDelay(2);
    }
    updatePendingWrite(conn);
}

void HttpServer::onMessage(const muduo::net::TcpConnectionPtr &conn, muduo::net::Buffer *buf)
{
    conn->getLoop()->assertInLoopThread();
    auto *state = getConnectionState(conn);
    if (!state)
    {
        buf->retrieveAll();
        conn->forceClose();
        return;
    }
    auto *context = &state->http;
    if (context->finished())
    {
        if (state->bufferPipeline && buf->readableBytes() <= kMaxPipelineBytes)
        {
            return;
        }
        buf->retrieveAll();
        if (state->bufferPipeline)
        {
            state->disconnected->store(true, std::memory_order_relaxed);
            conn->forceClose();
        }
        return;
    }

    // 第一种情况：HTTP 请求解析失败
    const bool ok = context->parseRequest(buf);
    if (Clock::now() >= state->deadline)
    {
        rejectReceiveTimeout(conn);
        return;
    }
    if (!ok)
    {
        context->markFinished();
        cancelReceiveTimer(conn, *state);
        buf->retrieveAll();
        auto status = HttpResponse::k400BadRequest;
        const char *reason = "Bad Request";
        switch (context->parseError())
        {
            case HttpContext::ParseError::kRequestLineTooLong:
                status = HttpResponse::k414UriTooLong;
                reason = "URI Too Long";
                break;
            case HttpContext::ParseError::kHeadersTooLarge:
                status = HttpResponse::k431RequestHeaderFieldsTooLarge;
                reason = "Request Header Fields Too Large";
                break;
            case HttpContext::ParseError::kBodyTooLarge:
                status = HttpResponse::k413PayloadTooLarge;
                reason = "Payload Too Large";
                break;
            case HttpContext::ParseError::kExpectationFailed:
                status = HttpResponse::k417ExpectationFailed;
                reason = "Expectation Failed";
                break;
            default:
                break;
        }
        sendRequestError(conn, status, reason, &context->request());
        return;
    }
    const bool sendContinue = context->takeContinueRequest();
    if (!context->gotAll())
    {
        if (sendContinue)
        {
            sendBytes(conn, "HTTP/1.1 100 Continue\r\n\r\n");
        }
        return;
    }
    const auto requestNumber = requestCount_.fetch_add(1, std::memory_order_relaxed) + 1;
    context->markFinished();
    cancelReceiveTimer(conn, *state);
    const bool keepAlive = reusable(context->request()) && ++state->completed < 100;
    state->bufferPipeline = keepAlive;
    if (!keepAlive)
    {
        buf->retrieveAll();
    }
    else if (buf->readableBytes() > kMaxPipelineBytes)
    {
        buf->retrieveAll();
        conn->forceClose();
        return;
    }

    // 1. 在 I/O 线程做非阻塞准入判断：绝不等待，满了立刻回 503
    bool admitted = false;
    {
        std::lock_guard<std::mutex> lock(workerMutex_);
        if (!stopping_.load() && inFlightTasks_ < maxInFlightTasks_)
        {
            ++inFlightTasks_;
            admitted = true;
        }
    }
    if (!admitted)
    {
        ++rejectedCount_;
        state->bufferPipeline = false;
        buf->retrieveAll();
        sendRequestError(
            conn, HttpResponse::k503ServiceUnavailable, "Service Unavailable", &context->request()
        );
        return;
    }
    const bool headersOnly = context->request().method() == HttpRequest::kHead;
    const bool http10 = context->request().version() == "HTTP/1.0";
    // 2. 拿到名额后，再交给 worker 线程池执行（Muduo 队列保持默认无界，run 不会阻塞 I/O）
    try
    {
        auto request = context->takeRequest();
        request.setRequestId(requestIdPrefix_ + std::to_string(requestNumber));
        request.setPeerAddress(conn->peerAddress().toIp());
        workers_.run(
            [this,
             conn,
             request = std::move(request),
             disconnected = state->disconnected,
             keepAlive]() mutable
            {
                processRequestOnWorker(
                    conn, std::move(request), std::move(disconnected), keepAlive
                );
            }
        );
    }
    catch (const std::exception &e)
    {
        // 入队失败，worker 不会执行此任务，必须立刻把刚才占的名额还回去！
        onWorkerTaskFinished();
        std::cerr << "[HttpServer] dispatch failed: " << e.what() << '\n';
        HttpResponse response;
        setInternalServerError(response);
        response.setCloseConnection(true);
        if (http10)
        {
            response.useHttp10();
        }
        sendHttpResponse(conn, response, headersOnly);
    }
    catch (...)
    {
        onWorkerTaskFinished();
        std::cerr << "[HttpServer] dispatch failed: unknown exception\n";
        HttpResponse response;
        setInternalServerError(response);
        response.setCloseConnection(true);
        if (http10)
        {
            response.useHttp10();
        }
        sendHttpResponse(conn, response, headersOnly);
    }
}

void HttpServer::sendHttpResponse(
    const muduo::net::TcpConnectionPtr &conn, const HttpResponse &response, bool headersOnly
)
{
    muduo::net::Buffer output;
    response.appendToBuffer(&output, headersOnly);
    if (sendBytes(conn, {output.peek(), output.readableBytes()}) && response.closeConnection())
    {
        closeSocket(conn);
    }
}

void HttpServer::handleRequest(HttpRequest &request, HttpResponse *response)
{
    if (router_.routeInPlace(request, response))
    {
        return;
    }
    if (httpCallback_)
    {
        httpCallback_(request, response);
        return;
    }

    // 没有匹配到对应路由
    response->setStatusCode(HttpResponse::k404NotFound);
    response->setStatusMessage("Not Found");
    response->setContentType("text/plain");
    response->setBody("Not Found\n");
}

void HttpServer::setIoThreadCount(std::size_t count)
{
    ensureConfigurable();
    if (count == 0 || count > static_cast<std::size_t>(std::numeric_limits<int>::max()))
    {
        throw std::invalid_argument("I/O thread count is out of range");
    }
    ioThreadCount_ = count;
}

void HttpServer::setWorkerThreadCount(std::size_t count)
{
    ensureConfigurable();
    if (count == 0 || count > static_cast<std::size_t>(std::numeric_limits<int>::max()))
    {
        throw std::invalid_argument("Worker thread count is out of range");
    }
    workerThreadCount_ = count;
}

void HttpServer::setMaxInFlightTasks(std::size_t limit)
{
    ensureConfigurable();
    if (limit == 0)
    {
        throw std::invalid_argument("Max in-flight tasks must be positive");
    }
    maxInFlightTasks_ = limit;
}

void HttpServer::setMaxConnections(std::size_t limit)
{
    ensureConfigurable();
    if (limit == 0)
    {
        throw std::invalid_argument("Connection limit must be positive");
    }
    maxConnections_ = limit;
}

std::size_t HttpServer::inFlightTasks() const
{
    std::lock_guard<std::mutex> lock(workerMutex_);
    return inFlightTasks_;
}

std::string HttpServer::metrics() const
{
    const auto metric = [](const char *name, auto value)
    {
        return std::string(name) + " " + std::to_string(value) + "\n";
    };
    return "# TYPE study_http_parsed_requests_total counter\n" +
        metric("study_http_parsed_requests_total", requestCount_.load(std::memory_order_relaxed)) +
        "# TYPE study_http_worker_exits_total counter\n" +
        metric("study_http_worker_exits_total", workerCount_.load(std::memory_order_relaxed)) +
        "# TYPE study_http_admission_rejected_total counter\n" +
        metric("study_http_admission_rejected_total",
               rejectedCount_.load(std::memory_order_relaxed)) +
        "# TYPE study_http_worker_errors_total counter\n" +
        metric("study_http_worker_errors_total", errorCount_.load(std::memory_order_relaxed)) +
        "# TYPE study_http_inflight gauge\n" + metric("study_http_inflight", inFlightTasks()) +
        "# TYPE study_http_io_threads gauge\n" + metric("study_http_io_threads", ioThreadCount_) +
        "# TYPE study_http_connections gauge\n" +
        metric("study_http_connections", listener_->connectionCount());
}

void HttpServer::sendRequestError(
    const muduo::net::TcpConnectionPtr &conn,
    HttpResponse::HttpStatusCode status,
    const char *reason,
    const HttpRequest *request
)
{
    HttpResponse response;
    response.setStatusCode(status);
    response.setContentType("text/plain");
    response.setBody(std::string(reason) + "\n");
    response.setCloseConnection(true);
    if (sslContext_)
    {
        addTlsSecurityHeaders(response);
    }
    if (request && request->version() == "HTTP/1.0")
    {
        response.useHttp10();
    }
    sendHttpResponse(conn, response, request && request->method() == HttpRequest::kHead);
}

void HttpServer::onWorkerTaskFinished() noexcept
{
    ++workerCount_;
    std::lock_guard<std::mutex> lock(workerMutex_);
    if (--inFlightTasks_ == 0)
    {
        workersDrained_.notify_all();
    }
}

void HttpServer::start()
{
    ensureConfigurable();
    started_ = true;
    workers_.start(static_cast<int>(workerThreadCount_));
    listener_->start(
        static_cast<int>(ioThreadCount_),
        maxConnections_,
        [this](const auto &conn) { onConnection(conn); },
        [this](const auto &conn, auto *buffer, auto) { onSocketMessage(conn, *buffer); },
        [this](const auto &conn) { updatePendingWrite(conn); }
    );
}

void HttpServer::processRequestOnWorker(
    muduo::net::TcpConnectionPtr conn,
    HttpRequest request,
    std::shared_ptr<std::atomic_bool> disconnected,
    bool keepAlive
)
{
    // RAII 名额守卫：保证无论怎么退出这个函数，最后一定会把在途名额还回去
    struct TaskGuard
    {
        HttpServer *self;
        ~TaskGuard()
        {
            self->onWorkerTaskFinished();
        }
    } guard{this};
    if (disconnected->load(std::memory_order_relaxed))
    {
        return;
    }
    // W1 创建属于自己的响应对象。
    const auto startedAt = Clock::now();
    HttpResponse response;
    response.setCloseConnection(!keepAlive);
    response.addHeader("X-Request-ID", request.requestId());
    if (sslContext_)
    {
        addTlsSecurityHeaders(response);
    }
    const bool headersOnly = request.method() == HttpRequest::kHead;
    if (!headersOnly && request.version() == "HTTP/1.1" &&
        request.getHeader("Accept").find("text/event-stream") != std::string::npos)
    {
        response.setStreamCancellation([disconnected]
                                       { return disconnected->load(std::memory_order_relaxed); });
        auto pending = std::make_shared<std::atomic_size_t>(0);
        response.setEventSink(
            [this, conn, disconnected, pending](std::string bytes, bool finished)
            {
                if (disconnected->load(std::memory_order_relaxed))
                {
                    return false;
                }
                const auto size = bytes.size();
                if (pending->fetch_add(size, std::memory_order_relaxed) + size > 64 * 1024)
                {
                    pending->fetch_sub(size, std::memory_order_relaxed);
                    disconnected->store(true, std::memory_order_relaxed);
                    queueForConnection(conn, [conn] { conn->forceClose(); });
                    return false;
                }
                try
                {
                    queueForConnection(
                        conn,
                        [this,
                         conn,
                         disconnected,
                         pending,
                         bytes = std::move(bytes),
                         size,
                         finished]
                        {
                            pending->fetch_sub(size, std::memory_order_relaxed);
                            if (!conn->connected() || disconnected->load(std::memory_order_relaxed))
                            {
                                return;
                            }
                            if (conn->outputBuffer()->readableBytes() > 128 * 1024)
                            {
                                disconnected->store(true, std::memory_order_relaxed);
                                conn->forceClose();
                                return;
                            }
                            if (sendBytes(conn, bytes) && finished)
                            {
                                closeSocket(conn);
                            }
                        }
                    );
                }
                catch (...)
                {
                    pending->fetch_sub(size, std::memory_order_relaxed);
                    return false;
                }
                return true;
            }
        );
    }
    bool errorResponseReady = false;
    try
    {
        // 中间件和路由逻辑。
        middlewareChain_.execute(
            request,
            response,
            [this, &request](const HttpRequest &, HttpResponse &resp)
            { handleRequest(request, &resp); },
            [&](std::exception_ptr, HttpResponse &resp)
            {
                setInternalServerError(resp, request.requestId(), sslContext_ != nullptr);
                errorResponseReady = true;
            }
        );
    }
    catch (const std::exception &e)
    {
        if (!errorResponseReady ||
            (!response.eventStreamStarted() &&
             response.statusCode() != HttpResponse::k500InternalServerError))
        {
            setInternalServerError(response, request.requestId(), sslContext_ != nullptr);
        }
        LOG_ERROR << "HTTP handler failed";
    }
    catch (...)
    {
        if (!errorResponseReady ||
            (!response.eventStreamStarted() &&
             response.statusCode() != HttpResponse::k500InternalServerError))
        {
            setInternalServerError(response, request.requestId(), sslContext_ != nullptr);
        }
        std::cerr << "[HttpServer] unknown exception\n";
    }
    if (errorResponseReady || response.statusCode() >= 500)
    {
        ++errorCount_;
    }
    const auto elapsed =
        std::chrono::duration_cast<std::chrono::milliseconds>(Clock::now() - startedAt);
    LOG_INFO << "HTTP request_id=" << request.requestId()
             << " status=" << static_cast<int>(response.statusCode())
             << " elapsed_ms=" << elapsed.count() << " streaming=" << response.eventStreamStarted();
    if (response.eventStreamStarted())
    {
        response.finishEventStream();
        return;
    }
    if (request.version() == "HTTP/1.0")
    {
        response.useHttp10();
    }
    try
    {
        queueForConnection(
            conn,
            [this, conn, headersOnly, response = std::move(response)]() mutable
            {
                if (conn->connected())
                {
                    sendWorkerResponse(conn, response, headersOnly);
                }
            }
        );
    }
    catch (const std::exception &e)
    {
        std::cerr << "[HttpServer] response dispatch failed: " << e.what() << '\n';
    }
}

void HttpServer::sendWorkerResponse(
    const muduo::net::TcpConnectionPtr &conn, HttpResponse &response, bool headersOnly
)
{
    auto *state = getConnectionState(conn);
    if (!state)
    {
        conn->forceClose();
        return;
    }
    if (stopping_.load() || !state->bufferPipeline)
    {
        response.setCloseConnection(true);
    }
    // Bound queued output from clients that submit requests but read slowly.
    if (conn->outputBuffer()->readableBytes() > 256 * 1024)
    {
        conn->forceClose();
        return;
    }
    sendHttpResponse(conn, response, headersOnly);
    state->bufferPipeline = false;
    if (response.closeConnection())
    {
        return;
    }
    state->http = HttpContext{};
    state->deadline = Clock::now() + kReceiveTimeout;
    armReceiveTimer(conn);
    auto *input = state->requestBuffer(conn);
    if (input->readableBytes() != 0)
    {
        onMessage(conn, input);
    }
}

void HttpServer::armReceiveTimer(const muduo::net::TcpConnectionPtr &conn)
{
    auto *state = getConnectionState(conn);
    if (!state || !conn->connected() || state->http.finished())
    {
        return;
    }
    const double remaining = std::chrono::duration<double>(state->deadline - Clock::now()).count();
    if (remaining <= 0)
    {
        rejectReceiveTimeout(conn);
        return;
    }
    std::weak_ptr<muduo::net::TcpConnection> weak = conn;
    state->receiveTimer = conn->getLoop()->runAfter(
        remaining,
        [this, weak]()
        {
            auto conn = weak.lock();
            if (!conn || !conn->connected())
            {
                return;
            }
            auto *state = getConnectionState(conn);
            if (!state || state->http.finished())
            {
                return;
            }
            state->receiveTimer.reset();
            armReceiveTimer(conn);
        }
    );
}

void HttpServer::rejectReceiveTimeout(const muduo::net::TcpConnectionPtr &conn)
{
    auto *state = getConnectionState(conn);
    if (!state || !conn->connected() || state->http.finished())
    {
        return;
    }
    state->http.markFinished();
    cancelReceiveTimer(conn, *state);
    state->requestBuffer(conn)->retrieveAll();
    if (state->tls && !state->tls->established())
    {
        conn->forceClose();
        return;
    }
    sendRequestError(
        conn, HttpResponse::k408RequestTimeout, "Request Timeout", &state->http.request()
    );
}
} // namespace http
