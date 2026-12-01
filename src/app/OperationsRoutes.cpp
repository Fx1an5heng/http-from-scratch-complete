#include "OperationsRoutes.h"
#include "Api.h"
#include "db/DbConnectionPool.h"
#include "queue/ChatOutbox.h"
#include "redis/Redis.h"

namespace http::app
{
bool registerOperations(http::HttpServer &server, http::db::DbConnectionPool &db,
    const redis::Client *redis, const queue::ChatOutbox *outbox)
{
    return server.Get(
               "/healthz", [](const auto &, auto *response) { response->setBody("ok\n"); }) &&
           server.Get("/readyz", http::app::api(
                                     [&db, redis](const auto &, auto *response)
                                     {
                                         auto lease = db.acquireFor(std::chrono::milliseconds(50));
                                         if (!lease || !lease->ping())
                                         {
                                             throw http::app::ApiError(
                                                 http::HttpResponse::k503ServiceUnavailable,
                                                 "MySQL unavailable");
                                         }
                                         lease.release();
                                         if (redis) { redis->command({"PING"}); }
                                         response->setBody("ready\n");
                                     })) &&
           server.Get("/metrics",
               [&server, outbox](const auto &, auto *response)
               {
                   response->setContentType("text/plain; version=0.0.4; charset=utf-8");
                   response->setBody(
                       server.metrics() + (outbox ? outbox->metrics() : std::string{}));
               });
}
} // namespace http::app
