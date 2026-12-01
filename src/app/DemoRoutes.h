#pragma once

namespace http
{
class HttpServer;
}
namespace http::db
{
class DbConnectionPool;
}

namespace http::app
{
bool registerDemoRoutes(HttpServer &server, db::DbConnectionPool &dbPool);
}
