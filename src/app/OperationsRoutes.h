#pragma once

namespace http
{
class HttpServer;
namespace db
{
class DbConnectionPool;
}
namespace queue
{
class ChatOutbox;
}
namespace redis
{
class Client;
}

namespace app
{
bool registerOperations(
    HttpServer &server,
    db::DbConnectionPool &db,
    const redis::Client *redis,
    const queue::ChatOutbox *outbox
);
}
} // namespace http
