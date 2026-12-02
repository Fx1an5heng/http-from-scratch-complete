#include "Application.h"
#include "Api.h"
#include "ApiPolicy.h"
#include "ChatRoutes.h"
#include "DemoRoutes.h"
#include "MediaRoutes.h"
#include "OperationsRoutes.h"
#include "ShutdownSignals.h"
#include "WebRoutes.h"
#include "http/HttpServer.h"
#include "media/ImageClassifier.h"

#include <muduo/base/Logging.h>
#include <muduo/net/EventLoop.h>
#include <muduo/net/InetAddress.h>

#include <iostream>
#include <memory>
#include <optional>
#include <stdexcept>
#include <utility>

namespace http::app
{
namespace
{
muduo::net::InetAddress makeListenAddress(const Settings &config)
{
    if (config.bind == "127.0.0.1")
    {
        return muduo::net::InetAddress(config.port, true);
    }
    if (config.bind == "0.0.0.0")
    {
        return muduo::net::InetAddress(config.port, false);
    }
    return muduo::net::InetAddress(config.bind, config.port);
}
} // namespace

struct StudyServer::Impl
{
    // 成员声明顺序严格保证逆序析构安全：
    // signals -> server (先排空工作线程与 I/O 线程) -> outbox -> db -> loop -> redis/media -> curl
    http::ai::CurlRuntime curl;
    Settings config;
    std::optional<http::media::ImageClassifier> image;
    std::optional<http::media::SpeechClient> speech;
    std::optional<http::redis::Client> redis;
    muduo::net::EventLoop loop;
    http::db::DbConnectionPool db;
    std::optional<http::queue::ChatOutbox> outbox;
    http::HttpServer server;
    http::app::ShutdownSignals signals;
    bool initialized = false;

    Impl(Settings cfg, std::string serverName)
        : config(std::move(cfg)),
          db(config.database),
          server(&loop, makeListenAddress(config), std::move(serverName)),
          signals(loop, server)
    {
        muduo::Logger::setLogLevel(config.logRequests ? muduo::Logger::INFO : muduo::Logger::WARN);
        if (!config.imageModel.empty())
        {
            image.emplace(config.imageModel, config.imageLabels);
        }
        if (config.speech)
        {
            speech.emplace(std::move(*config.speech));
        }
        if (config.redis)
        {
            redis.emplace(std::move(*config.redis));
        }
        if (config.broker)
        {
            outbox.emplace(db, std::move(*config.broker));
        }
        if (config.tls)
        {
            server.setSslConfig(*config.tls);
        }
        server.setIoThreadCount(config.ioThreads);
        server.setWorkerThreadCount(config.workers);
        server.setMaxInFlightTasks(config.inflight);
        server.setMaxConnections(config.maxConnections);
    }

    void initializeMiddleware()
    {
        if (!registerApiPolicy(server, std::move(config.corsOrigins)))
        {
            throw std::runtime_error("API policy registration failed");
        }
        if (redis &&
            !http::redis::enableRateLimit(
                server,
                *redis,
                config.authRate,
                config.apiRate,
                config.rateWindow,
                config.trustProxy
            ))
        {
            throw std::runtime_error("Redis middleware registration failed");
        }
    }

    void initializeSession()
    {
        std::unique_ptr<http::session::SessionStorage> storage;
        if (redis)
        {
            storage = std::make_unique<http::redis::Storage>(*redis, config.sessionTtl);
        }
        else
        {
            storage = std::make_unique<http::session::MemorySessionStorage>();
        }
        server.setSessionManager(
            std::make_unique<http::session::SessionManager>(
                std::move(storage), config.sessionTtl, config.secureCookie
            )
        );
    }

    void initializeRouter()
    {
        if (!registerOperations(
                server, db, redis ? &*redis : nullptr, outbox ? &*outbox : nullptr
            ) ||
            !http::app::registerWebRoutes(server, config.webRoot) ||
            !http::app::registerAccountRoutes(server, db, std::move(config.registerInviteCode)) ||
            !http::app::registerMediaRoutes(
                server,
                db,
                image ? &*image : nullptr,
                speech ? &*speech : nullptr,
                redis ? &*redis : nullptr,
                config.dailyTtsLimit
            ) ||
            !http::chat::registerChatRoutes(
                server,
                db,
                config.models,
                outbox.has_value(),
                redis ? &*redis : nullptr,
                config.dailyChatLimit
            ) ||
            (config.demos && !http::app::registerDemoRoutes(server, db)))
        {
            throw std::runtime_error("Route registration failed");
        }
    }
};

StudyServer::StudyServer(Settings config, std::string name)
    : impl_(std::make_unique<Impl>(std::move(config), std::move(name)))
{
}

StudyServer::~StudyServer() = default;

void StudyServer::setIoThreadCount(unsigned count)
{
    impl_->config.ioThreads = count;
    impl_->server.setIoThreadCount(count);
}

void StudyServer::setWorkerThreadCount(unsigned count)
{
    impl_->config.workers = count;
    impl_->server.setWorkerThreadCount(count);
}

void StudyServer::initialize()
{
    if (impl_->initialized)
    {
        return;
    }
    impl_->initializeMiddleware();
    impl_->initializeSession();
    impl_->initializeRouter();
    impl_->initialized = true;
}

void StudyServer::start()
{
    if (!impl_->initialized)
    {
        initialize();
    }
    if (impl_->outbox)
    {
        impl_->outbox->start();
    }
    impl_->server.start();
    std::cout << (impl_->config.tls ? "HTTPS" : "HTTP") << " server listening on "
              << impl_->config.bind << ":" << impl_->config.port << std::endl;
    impl_->loop.loop();
}
} // namespace http::app
