#pragma once

namespace http
{
class HttpServer;

namespace db
{
class DbConnectionPool;
}
} // namespace http

namespace http::ai
{
class ModelCatalog;
}
namespace http::redis
{
class Client;
}

namespace http::chat
{
// 注册聊天业务相关的 HTTP 路由。
bool registerChatRoutes(
    HttpServer &server,
    db::DbConnectionPool &pool,
    const ai::ModelCatalog &models,
    bool useOutbox = false,
    const redis::Client *redis = nullptr,
    unsigned dailyChatLimit = 0
);
} // namespace http::chat
