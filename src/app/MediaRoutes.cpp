#include "MediaRoutes.h"

#include "Api.h"
#include "db/DbConnectionPool.h"
#include "media/ImageClassifier.h"
#include "media/SpeechClient.h"
#include "redis/Redis.h"

#include <cppconn/resultset.h>
#include <openssl/rand.h>

#include <array>
#include <chrono>
#include <memory>

namespace http::app
{
namespace
{
db::DbConnectionPool::Lease acquire(db::DbConnectionPool &pool)
{
    auto lease = pool.acquireFor(std::chrono::milliseconds(500));
    if (!lease)
    {
        throw ApiError(HttpResponse::k503ServiceUnavailable, "Database temporarily unavailable");
    }
    return lease;
}

std::string newTaskId()
{
    std::array<unsigned char, 24> bytes;
    if (RAND_bytes(bytes.data(), bytes.size()) != 1)
    {
        throw std::runtime_error("Task ID generation failed");
    }
    std::string id;
    constexpr char alphabet[] = "0123456789abcdef";
    for (auto c : bytes)
    {
        id.push_back(alphabet[c >> 4]);
        id.push_back(alphabet[c & 15]);
    }
    return id;
}
} // namespace

bool registerMediaRoutes(
    HttpServer &server,
    db::DbConnectionPool &pool,
    media::ImageClassifier *image,
    media::SpeechClient *speech,
    const redis::Client *redis,
    unsigned dailyTtsLimit
)
{
    auto *sessions = server.getSessionManager();
    return server.Get(
               "/api/media",
               api(
                   [sessions, image, speech](const HttpRequest &req, HttpResponse *resp)
                   {
                       authenticatedUser(*sessions, req, *resp);
                       reply(
                           *resp,
                           HttpResponse::k200Ok,
                           {{"image", image != nullptr}, {"speech", speech != nullptr}}
                       );
                   }
               )
           ) &&
        server.Post(
            "/api/classify",
            api(
                [sessions, image](const HttpRequest &req, HttpResponse *resp)
                {
                    authenticatedUser(*sessions, req, *resp);
                    if (!image)
                    {
                        throw ApiError(
                            HttpResponse::k503ServiceUnavailable, "Image model is not configured"
                        );
                    }
                    const auto bytes = textField(readObject(req), "base64", 4, 1000000);
                    reply(*resp, HttpResponse::k200Ok, image->classify(bytes));
                }
            )
        ) &&
        server.Post(
            "/api/tts",
            api(
                [sessions, speech, &pool, redis, dailyTtsLimit](
                    const HttpRequest &req, HttpResponse *resp
                )
                {
                    const auto owner = authenticatedUser(*sessions, req, *resp);
                    if (!speech)
                    {
                        throw ApiError(
                            HttpResponse::k503ServiceUnavailable, "Speech is not configured"
                        );
                    }
                    const auto text = textField(readObject(req), "text", 1, 16384);
                    if (redis && dailyTtsLimit > 0)
                    {
                        if (const auto retryAfter = redis::consumeQuota(
                                *redis, "quota:tts:" + owner, dailyTtsLimit, 86400
                            ))
                        {
                            resp->addHeader("Retry-After", std::to_string(*retryAfter));
                            throw ApiError(
                                HttpResponse::k429TooManyRequests,
                                "Daily TTS quota reached for this account"
                            );
                        }
                    }
                    const auto id = newTaskId();
                    const auto providerId = speech->create(text, req.requestId());
                    auto lease = acquire(pool);
                    auto stmt = lease->prepare(
                        "INSERT INTO ai_study.speech_tasks (task_id, "
                        "provider_id, user_id) VALUES (?, ?, ?)"
                    );
                    stmt->setString(1, id);
                    stmt->setString(2, providerId);
                    stmt->setString(3, owner);
                    if (stmt->executeUpdate() != 1)
                    {
                        throw std::runtime_error("Speech task insert failed");
                    }
                    reply(
                        *resp, HttpResponse::k202Accepted, {{"task_id", id}, {"status", "pending"}}
                    );
                }
            )
        ) &&
        server.addDynamicRoute(
            HttpRequest::kGet,
            "/api/tts/:id",
            api(
                [sessions, speech, &pool](const HttpRequest &req, HttpResponse *resp)
                {
                    const auto owner = authenticatedUser(*sessions, req, *resp);
                    if (!speech)
                    {
                        throw ApiError(
                            HttpResponse::k503ServiceUnavailable, "Speech is not configured"
                        );
                    }
                    const auto id = req.getPathParameters("id");
                    std::string providerId;
                    if (id.size() == 48)
                    {
                        auto lease = acquire(pool);
                        auto stmt = lease->prepare(
                            "SELECT provider_id FROM ai_study.speech_tasks "
                            "WHERE task_id = ? AND user_id = ? AND created_at > "
                            "NOW() - INTERVAL 3 DAY"
                        );
                        stmt->setString(1, id);
                        stmt->setString(2, owner);
                        std::unique_ptr<sql::ResultSet> result(stmt->executeQuery());
                        if (result->next())
                        {
                            providerId = result->getString(1).asStdString();
                        }
                    }
                    if (providerId.empty())
                    {
                        throw ApiError(HttpResponse::k404NotFound, "Speech task not found");
                    }
                    reply(*resp, HttpResponse::k200Ok, speech->query(providerId, req.requestId()));
                }
            )
        );
}
} // namespace http::app
