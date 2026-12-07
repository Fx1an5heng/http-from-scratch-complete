#include "ChatRoutes.h"
#include "ai/ModelClient.h"
#include "app/Api.h"
#include "db/DbConnectionPool.h"
#include "redis/Redis.h"

#include <cppconn/resultset.h>

#include <algorithm>
#include <chrono>
#include <cstdint>
#include <limits>
#include <memory>
#include <optional>
#include <string_view>

namespace http::chat
{
namespace
{
using app::ApiError;
using app::Json;
using app::reply;
using Pool = db::DbConnectionPool;
using Status = HttpResponse;

Pool::Lease acquire(Pool &pool)
{
    auto lease = pool.acquireFor(std::chrono::milliseconds(500));
    if (!lease)
    {
        throw ApiError(Status::k503ServiceUnavailable, "Database temporarily unavailable");
    }
    return lease;
}

std::string newConversationId(Pool::Lease &lease)
{
    auto stmt = lease->prepare("SELECT UUID()");
    std::unique_ptr<sql::ResultSet> result(stmt->executeQuery());
    if (!result->next())
    {
        throw std::runtime_error("UUID query returned no row");
    }
    return result->getString(1).asStdString();
}

std::string trimWhitespace(const std::string &value)
{
    const auto first = value.find_first_not_of(" \t\r\n");
    if (first == std::string::npos)
    {
        return {};
    }
    const auto last = value.find_last_not_of(" \t\r\n");
    return value.substr(first, last - first + 1);
}

void createConversation(
    const HttpRequest &request,
    HttpResponse &response,
    Pool &pool,
    const std::string &user,
    const ai::ModelCatalog &models,
    bool useOutbox
)
{
    const auto data = app::readObject(request);
    const auto title = trimWhitespace(app::textField(data, "title", 1, 200));
    if (title.empty())
    {
        throw ApiError(Status::k400BadRequest, "Title cannot be blank");
    }
    const auto question = app::textField(data, "question", 1, 4096);
    const auto model =
        data.contains("model") ? app::textField(data, "model", 1, 32) : models.defaultKey();
    if (!model.empty())
    {
        models.at(model);
    }
    auto lease = acquire(pool);
    const auto id = newConversationId(lease);
    lease->beginTransaction();
    {
        auto stmt = lease->prepare(
            "INSERT INTO ai_study.conversations "
            "(conversation_id, title, user_id, model_key) VALUES (?, ?, ?, ?)"
        );
        stmt->setString(1, id);
        stmt->setString(2, title);
        stmt->setString(3, user);
        stmt->setString(4, model);
        if (stmt->executeUpdate() != 1)
        {
            throw std::runtime_error("Conversation insert failed");
        }
    }
    {
        auto stmt = lease->prepare(
            std::string("INSERT INTO ") +
            (useOutbox ? "ai_study.chat_outbox " : "ai_study.chat_messages ") +
            "(conversation_id, seq_no, role, content) VALUES (?, 1, 'user', ?)"
        );
        stmt->setString(1, id);
        stmt->setString(2, question);
        if (stmt->executeUpdate() != 1)
        {
            throw std::runtime_error("Message insert failed");
        }
    }
    // Lease rolls back an unfinished transaction if either statement throws.
    lease->commitTransaction();
    reply(response, Status::k201Created, {{"conversation_id", id}, {"message_count", 1}});
}

std::string conversationId(const HttpRequest &request)
{
    auto id = request.getPathParameters("id");
    if (id.empty() || id.size() > 64)
    {
        throw ApiError(Status::k400BadRequest, "Invalid conversation ID");
    }
    return id;
}

std::pair<std::string, std::string> ownedConversation(
    Pool::Lease &lease, const std::string &id, const std::string &user, bool lock = false
)
{
    auto stmt = lease->prepare(
        std::string(
            "SELECT title, model_key FROM ai_study.conversations "
            "WHERE conversation_id = ? AND user_id = ?"
        ) +
        (lock ? " FOR UPDATE" : "")
    );
    stmt->setString(1, id);
    stmt->setString(2, user);
    std::unique_ptr<sql::ResultSet> result(stmt->executeQuery());
    if (!result->next())
    {
        throw ApiError(Status::k404NotFound, "Conversation not found");
    }
    auto model = result->getString(2).asStdString();
    // Keep conversation history usable after replacing the retired provider.
    if (model == "doubao")
    {
        model = "deepseek";
    }
    return {result->getString(1).asStdString(), std::move(model)};
}

unsigned limitFrom(const HttpRequest &request, unsigned fallback)
{
    auto parameter = request.getQueryParameters("limit");
    if (parameter.empty())
    {
        return fallback;
    }
    const auto value = static_cast<unsigned>(app::unsignedValue(parameter, 100));
    if (!value)
    {
        throw ApiError(Status::k400BadRequest, "limit must be at least 1");
    }
    return value;
}

void readConversation(
    const HttpRequest &request, HttpResponse &response, Pool &pool, const std::string &user
)
{
    const auto id = conversationId(request);
    const auto after = request.getQueryParameters("after");
    const auto seq =
        after.empty() ? 0 : app::unsignedValue(after, std::numeric_limits<std::uint32_t>::max());
    const auto limit = limitFrom(request, 100);
    auto lease = acquire(pool);
    const auto [title, model] = ownedConversation(lease, id, user);
    auto stmt = lease->prepare(
        "SELECT seq_no, role, content FROM ai_study.visible_chat_messages "
        "WHERE conversation_id = ? AND seq_no > ? ORDER BY seq_no LIMIT ?"
    );
    stmt->setString(1, id);
    stmt->setUInt64(2, seq);
    stmt->setUInt(3, limit + 1);
    std::unique_ptr<sql::ResultSet> result(stmt->executeQuery());
    Json rows = Json::array();
    Json next = nullptr;
    std::size_t encoded = 0;
    while (result->next())
    {
        Json row{
            {"seq_no", result->getUInt(1)},
            {"role", result->getString(2).asStdString()},
            {"content", result->getString(3).asStdString()}
        };
        encoded += row.dump().size();
        if (rows.size() == limit || (!rows.empty() && encoded > 256 * 1024))
        {
            next = rows.back()["seq_no"];
            break;
        }
        rows.push_back(std::move(row));
    }
    reply(
        response,
        Status::k200Ok,
        {{"conversation_id", id},
         {"title", title},
         {"model", model},
         {"messages", std::move(rows)},
         {"next_after", std::move(next)}}
    );
}

struct ActivityCursor
{
    std::string mysqlTimestamp;
    std::string conversationId;
};

std::optional<ActivityCursor> parseActivityCursor(const std::string &raw)
{
    if (raw.empty())
    {
        return std::nullopt;
    }
    // Format: 20 digits (YYYYMMDDHHMMSSffffff) + '_' + conversation_id
    if (raw.size() < 22 || raw.size() > 90 || raw[20] != '_')
    {
        throw ApiError(Status::k400BadRequest, "Invalid cursor");
    }
    for (std::size_t i = 0; i < 20; ++i)
    {
        if (raw[i] < '0' || raw[i] > '9')
        {
            throw ApiError(Status::k400BadRequest, "Invalid cursor");
        }
    }
    std::string ts;
    ts.reserve(26);
    ts.append(raw, 0, 4).push_back('-');
    ts.append(raw, 4, 2).push_back('-');
    ts.append(raw, 6, 2).push_back(' ');
    ts.append(raw, 8, 2).push_back(':');
    ts.append(raw, 10, 2).push_back(':');
    ts.append(raw, 12, 2).push_back('.');
    ts.append(raw, 14, 6);
    return ActivityCursor{std::move(ts), raw.substr(21)};
}

void listConversations(
    const HttpRequest &request, HttpResponse &response, Pool &pool, const std::string &user
)
{
    const auto limit = limitFrom(request, 30);
    const auto cursor = parseActivityCursor(request.getQueryParameters("after"));
    auto lease = acquire(pool);
    std::unique_ptr<sql::PreparedStatement> stmt;
    if (!cursor)
    {
        stmt = lease->prepare(
            "SELECT conversation_id, title, DATE_FORMAT(updated_at, '%Y%m%d%H%i%s%f') "
            "FROM ai_study.conversations "
            "WHERE user_id = ? "
            "ORDER BY updated_at DESC, conversation_id DESC LIMIT ?"
        );
        stmt->setString(1, user);
        stmt->setUInt(2, limit + 1);
    }
    else
    {
        stmt = lease->prepare(
            "SELECT conversation_id, title, DATE_FORMAT(updated_at, '%Y%m%d%H%i%s%f') "
            "FROM ai_study.conversations "
            "WHERE user_id = ? AND (updated_at < ? OR (updated_at = ? AND conversation_id < ?)) "
            "ORDER BY updated_at DESC, conversation_id DESC LIMIT ?"
        );
        stmt->setString(1, user);
        stmt->setString(2, cursor->mysqlTimestamp);
        stmt->setString(3, cursor->mysqlTimestamp);
        stmt->setString(4, cursor->conversationId);
        stmt->setUInt(5, limit + 1);
    }
    std::unique_ptr<sql::ResultSet> result(stmt->executeQuery());
    Json rows = Json::array();
    Json next = nullptr;
    std::string lastStamp;
    while (result->next())
    {
        if (rows.size() == limit)
        {
            next = lastStamp + "_" + rows.back()["conversation_id"].get<std::string>();
            break;
        }
        rows.push_back(
            {{"conversation_id", result->getString(1).asStdString()},
             {"title", result->getString(2).asStdString()}}
        );
        lastStamp = result->getString(3).asStdString();
    }
    reply(
        response,
        Status::k200Ok,
        {{"conversations", std::move(rows)}, {"next_after", std::move(next)}}
    );
}

void renameConversation(
    const HttpRequest &request, HttpResponse &response, Pool &pool, const std::string &user
)
{
    const auto id = conversationId(request);
    const auto data = app::readObject(request);
    const auto title = trimWhitespace(app::textField(data, "title", 1, 200));
    if (title.empty())
    {
        throw ApiError(Status::k400BadRequest, "Title cannot be blank");
    }
    auto lease = acquire(pool);
    lease->beginTransaction();
    ownedConversation(lease, id, user, true);
    {
        auto stmt = lease->prepare(
            "UPDATE ai_study.conversations SET title = ?, updated_at = updated_at "
            "WHERE conversation_id = ? AND user_id = ?"
        );
        stmt->setString(1, title);
        stmt->setString(2, id);
        stmt->setString(3, user);
        stmt->executeUpdate();
    }
    lease->commitTransaction();
    reply(response, Status::k200Ok, {{"conversation_id", id}, {"title", title}});
}

void deleteConversation(
    const HttpRequest &request, HttpResponse &response, Pool &pool, const std::string &user
)
{
    const auto id = conversationId(request);
    auto lease = acquire(pool);
    auto stmt = lease->prepare(
        "DELETE FROM ai_study.conversations WHERE conversation_id = ? AND user_id = ?"
    );
    stmt->setString(1, id);
    stmt->setString(2, user);
    if (stmt->executeUpdate() != 1)
    {
        throw ApiError(Status::k404NotFound, "Conversation not found");
    }
    reply(response, Status::k200Ok, {{"deleted", true}});
}

struct Context
{
    unsigned lastSequence = 0;//乐观锁
    Json messages = Json::array();
    std::string model;
};

Context loadContext(Pool &pool, const std::string &id, const std::string &owner)
{
    auto lease = acquire(pool);
    Context context;
    context.model = ownedConversation(lease, id, owner).second;
    auto stmt = lease->prepare(
        "SELECT seq_no, role, content FROM ai_study.visible_chat_messages "
        "WHERE conversation_id = ? ORDER BY seq_no DESC LIMIT 30"
    );
    stmt->setString(1, id);
    std::unique_ptr<sql::ResultSet> result(stmt->executeQuery());
    std::size_t budget = 32 * 1024;
    while (result->next())
    {
        if (!context.lastSequence)
        {
            context.lastSequence = result->getUInt(1);
        }
        auto message = result->getString(3).asStdString();
        if (message.size() > budget)
        {
            break;
        }
        auto role = result->getString(2).asStdString();
        // Newer questions take precedence over an unanswered question the user moved on from.
        if (role == "user" && !context.messages.empty() &&
            context.messages.back()["role"] == "user")
        {
            continue;
        }
        budget -= message.size();
        context.messages.push_back({{"role", std::move(role)}, {"content", std::move(message)}});
    }
    std::reverse(context.messages.begin(), context.messages.end());
    return context;
}

void saveTurn(
    Pool &pool,
    const std::string &id,
    const std::string &owner,
    unsigned expected,
    const std::string &question,
    const std::string &answer,
    const std::string &model,
    bool useOutbox
)
{
    auto lease = acquire(pool);
    lease->beginTransaction();
    ownedConversation(lease, id, owner, true);
    {
        auto stmt = lease->prepare(
            "SELECT seq_no FROM ai_study.visible_chat_messages "
            "WHERE conversation_id = ? ORDER BY seq_no DESC LIMIT 1"
        );
        stmt->setString(1, id);
        std::unique_ptr<sql::ResultSet> result(stmt->executeQuery());
        if (!result->next() || result->getUInt(1) != expected)
        {
            throw ApiError(
                Status::k409Conflict, "Conversation changed while the model was running"
            );
        }
    }
    auto stmt = lease->prepare(
        std::string("INSERT INTO ") +
        (useOutbox ? "ai_study.chat_outbox " : "ai_study.chat_messages ") +
        "(conversation_id, seq_no, role, content) VALUES (?, ?, ?, ?)"
    );
    auto append = [&](const char *role, const std::string &text)
    {
        stmt->setString(1, id);
        stmt->setUInt(2, ++expected);
        stmt->setString(3, role);
        stmt->setString(4, text);
        if (stmt->executeUpdate() != 1)
        {
            throw std::runtime_error("Message insert failed");
        }
    };
    if (!question.empty())
    {
        append("user", question);
    }
    append("assistant", answer);
    stmt = lease->prepare(
        "UPDATE ai_study.conversations SET model_key = ?, updated_at = CURRENT_TIMESTAMP(6) "
        "WHERE conversation_id = ?"
    );
    stmt->setString(1, model);
    stmt->setString(2, id);
    stmt->executeUpdate();
    stmt.reset();
    lease->commitTransaction();
}

void replaceAssistantReply(
    Pool &pool,
    const std::string &id,
    const std::string &owner,
    unsigned targetSeq,
    const std::string &answer,
    const std::string &model
)
{
    auto lease = acquire(pool);
    lease->beginTransaction();
    ownedConversation(lease, id, owner, true);
    {
        auto stmt = lease->prepare(
            "SELECT seq_no, role FROM ai_study.visible_chat_messages "
            "WHERE conversation_id = ? ORDER BY seq_no DESC LIMIT 1"
        );
        stmt->setString(1, id);
        std::unique_ptr<sql::ResultSet> result(stmt->executeQuery());
        if (!result->next() || result->getUInt(1) != targetSeq ||
            result->getString(2).asStdString() != "assistant")
        {
            throw ApiError(
                Status::k409Conflict, "Conversation changed while the model was running"
            );
        }
    }

    // Lock outbox row first so concurrent RabbitMQ transfer cannot move it between check and
    // update.
    bool updatedOutbox = false;
    {
        auto lock = lease->prepare(
            "SELECT event_id FROM ai_study.chat_outbox WHERE "
            "conversation_id = ? AND seq_no = ? FOR UPDATE"
        );
        lock->setString(1, id);
        lock->setUInt(2, targetSeq);
        std::unique_ptr<sql::ResultSet> present(lock->executeQuery());
        if (present->next())
        {
            present.reset();
            lock.reset();
            auto upd = lease->prepare(
                "UPDATE ai_study.chat_outbox SET content = ? "
                "WHERE conversation_id = ? AND seq_no = ? AND role = 'assistant'"
            );
            upd->setString(1, answer);
            upd->setString(2, id);
            upd->setUInt(3, targetSeq);
            upd->executeUpdate();
            updatedOutbox = true;
        }
    }
    if (!updatedOutbox)
    {
        auto lock = lease->prepare(
            "SELECT seq_no FROM ai_study.chat_messages "
            "WHERE conversation_id = ? AND seq_no = ? AND role = 'assistant' FOR UPDATE"
        );
        lock->setString(1, id);
        lock->setUInt(2, targetSeq);
        std::unique_ptr<sql::ResultSet> present(lock->executeQuery());
        if (!present->next())
        {
            throw ApiError(
                Status::k409Conflict, "Conversation changed while the model was running"
            );
        }
        present.reset();
        lock.reset();
        auto upd = lease->prepare(
            "UPDATE ai_study.chat_messages SET content = ? "
            "WHERE conversation_id = ? AND seq_no = ? AND role = 'assistant'"
        );
        upd->setString(1, answer);
        upd->setString(2, id);
        upd->setUInt(3, targetSeq);
        upd->executeUpdate();
    }
    {
        auto stmt = lease->prepare(
            "UPDATE ai_study.conversations SET model_key = ?, updated_at = CURRENT_TIMESTAMP(6) "
            "WHERE conversation_id = ?"
        );
        stmt->setString(1, model);
        stmt->setString(2, id);
        stmt->executeUpdate();
    }
    lease->commitTransaction();
}

void enforceDailyChatQuota(
    const redis::Client *redis,
    unsigned dailyLimit,
    const std::string &owner,
    HttpResponse &response
)
{
    if (!redis || !dailyLimit)
    {
        return;
    }
    if (const auto retryAfter =
            redis::consumeQuota(*redis, "quota:chat:" + owner, dailyLimit, 86400))
    {
        response.addHeader("Retry-After", std::to_string(*retryAfter));
        throw ApiError(Status::k429TooManyRequests, "Daily AI quota reached for this account");
    }
}

void replyToConversation(
    const HttpRequest &request,
    HttpResponse &response,
    Pool &pool,
    const std::string &owner,
    const ai::ModelCatalog &models,
    bool useOutbox,
    const redis::Client *redis,
    unsigned dailyChatLimit,
    bool stream = false
)
{
    const auto id = conversationId(request);
    const auto input = app::readObject(request);
    auto question =
        input.contains("question") ? app::textField(input, "question", 1, 4096) : std::string{};
    auto context = loadContext(pool, id, owner);
    if (context.messages.empty() ||
        context.lastSequence >= std::numeric_limits<unsigned>::max() - 1)
    {
        throw ApiError(Status::k409Conflict, "Conversation has no usable history or is full");
    }
    const bool pending = context.messages.back()["role"] == "user";
    if (question.empty() && !pending)
    {
        throw ApiError(Status::k409Conflict, "A new question is required");
    }
    if (!question.empty())
    {
        if (pending)
        {
            context.messages.erase(context.messages.end() - 1);
        }
        context.messages.push_back({{"role", "user"}, {"content", question}});
    }
    auto model = input.contains("model") ? app::textField(input, "model", 1, 32) : context.model;
    if (model.empty())
    {
        model = models.defaultKey();
    }
    const auto &strategy = models.at(model);
    enforceDailyChatQuota(redis, dailyChatLimit, owner, response);
    //流式专属逻辑
    ai::AIStrategy::Emit emit;
    ai::ModelCall call{request.requestId(), {}};
    if (stream)
    {
        if (!response.startEventStream())
        {
            throw ApiError(
                Status::k400BadRequest, "Streaming requires HTTP/1.1 and Accept: text/event-stream"
            );
        }
        call.cancelled = [&response]
        {
            return response.eventStreamCancelled();
        };
        response.sendEvent("ready", Json{{"model", model}}.dump());
        emit = [&response](std::string_view token)
        {
            return response.sendEvent("delta", Json{{"text", token}}.dump());
        };
    }
    const auto answer = strategy.chat(std::move(context.messages), emit, call);
    if (call.isCancelled())
    {
        throw ApiError(Status::k503ServiceUnavailable, "Stream was interrupted");
    }
    saveTurn(pool, id, owner, context.lastSequence, question, answer, model, useOutbox);
    const Json result{{"answer", answer}};
    if (stream)
    {
        response.sendEvent("done", result.dump());
    }
    else
    {
        reply(response, Status::k200Ok, result);
    }
}

void regenerateLastReply(
    const HttpRequest &request,
    HttpResponse &response,
    Pool &pool,
    const std::string &owner,
    const ai::ModelCatalog &models,
    bool useOutbox,
    const redis::Client *redis,
    unsigned dailyChatLimit
)
{
    const auto id = conversationId(request);
    const auto input = app::readObject(request);
    auto context = loadContext(pool, id, owner);
    if (context.messages.empty())
    {
        throw ApiError(Status::k409Conflict, "Conversation has no usable history");
    }
    const bool replaceExisting = context.messages.back()["role"] == "assistant";
    if (replaceExisting)
    {
        context.messages.erase(context.messages.end() - 1);
        if (context.messages.empty() || context.messages.back()["role"] != "user")
        {
            throw ApiError(Status::k409Conflict, "No user prompt available to regenerate");
        }
    }
    auto model = input.contains("model") ? app::textField(input, "model", 1, 32) : context.model;
    if (model.empty())
    {
        model = models.defaultKey();
    }
    const auto &strategy = models.at(model);
    enforceDailyChatQuota(redis, dailyChatLimit, owner, response);
    const bool stream = request.getHeader("Accept").find("text/event-stream") != std::string::npos;
    ai::AIStrategy::Emit emit;
    ai::ModelCall call{request.requestId(), {}};
    if (stream)
    {
        if (!response.startEventStream())
        {
            throw ApiError(
                Status::k400BadRequest, "Streaming requires HTTP/1.1 and Accept: text/event-stream"
            );
        }
        call.cancelled = [&response]
        {
            return response.eventStreamCancelled();
        };
        response.sendEvent("ready", Json{{"model", model}}.dump());
        emit = [&response](std::string_view token)
        {
            return response.sendEvent("delta", Json{{"text", token}}.dump());
        };
    }
    const auto answer = strategy.chat(std::move(context.messages), emit, call);
    if (call.isCancelled())
    {
        throw ApiError(Status::k503ServiceUnavailable, "Stream was interrupted");
    }
    if (replaceExisting)
    {
        replaceAssistantReply(pool, id, owner, context.lastSequence, answer, model);
    }
    else
    {
        saveTurn(pool, id, owner, context.lastSequence, "", answer, model, useOutbox);
    }
    const Json result{{"answer", answer}};
    if (stream)
    {
        response.sendEvent("done", result.dump());
    }
    else
    {
        reply(response, Status::k200Ok, result);
    }
}
} // namespace

bool registerChatRoutes(
    HttpServer &server,
    Pool &pool,
    const ai::ModelCatalog &models,
    bool useOutbox,
    const redis::Client *redis,
    unsigned dailyChatLimit
)
{
    auto *sessions = server.getSessionManager();
    if (!sessions)
    {
        throw std::logic_error("Chat routes require a session manager");
    }
    using Handler = void (*)(const HttpRequest &, HttpResponse &, Pool &, const std::string &);
    const auto requireOwner = [&pool, sessions](Handler fn)
    {
        return app::api(
            [&pool, sessions, fn](const HttpRequest &request, HttpResponse *response)
            {
                auto user = app::authenticatedUser(*sessions, request, *response);
                fn(request, *response, pool, user);
            }
        );
    };
    return server.Get(
               "/api/models",
               app::api(
                   [sessions, &models](const auto &request, auto *response)
                   {
                       app::authenticatedUser(*sessions, request, *response);
                       reply(
                           *response,
                           Status::k200Ok,
                           {{"model_options", models.names()}, {"default", models.defaultKey()}}
                       );
                   }
               )
           ) &&
        server.Post(
            "/api/conversations",
            app::api(
                [sessions, &pool, &models, useOutbox](const auto &request, auto *response)
                {
                    const auto owner = app::authenticatedUser(*sessions, request, *response);
                    createConversation(request, *response, pool, owner, models, useOutbox);
                }
            )
        ) &&
        server.Get("/api/conversations", requireOwner(listConversations)) &&
        server.addDynamicRoute(
            HttpRequest::kGet, "/api/conversations/:id", requireOwner(readConversation)
        ) &&
        server.addDynamicRoute(
            HttpRequest::kPatch, "/api/conversations/:id", requireOwner(renameConversation)
        ) &&
        server.addDynamicRoute(
            HttpRequest::kDelete, "/api/conversations/:id", requireOwner(deleteConversation)
        ) &&
        server.addDynamicRoute(
            HttpRequest::kPost,
            "/api/conversations/:id/reply",
            app::api(
                [&pool, sessions, &models, useOutbox, redis, dailyChatLimit](
                    const HttpRequest &request, HttpResponse *response
                )
                {
                    const auto owner = app::authenticatedUser(*sessions, request, *response);
                    replyToConversation(
                        request, *response, pool, owner, models, useOutbox, redis, dailyChatLimit
                    );
                }
            )
        ) &&
        server.addDynamicRoute(
            HttpRequest::kPost,
            "/api/conversations/:id/stream",
            app::api(
                [&pool, sessions, &models, useOutbox, redis, dailyChatLimit](
                    const HttpRequest &request, HttpResponse *response
                )
                {
                    const auto owner = app::authenticatedUser(*sessions, request, *response);
                    replyToConversation(
                        request,
                        *response,
                        pool,
                        owner,
                        models,
                        useOutbox,
                        redis,
                        dailyChatLimit,
                        true
                    );
                }
            )
        ) &&
        server.addDynamicRoute(
            HttpRequest::kPost,
            "/api/conversations/:id/regenerate",
            app::api(
                [&pool, sessions, &models, useOutbox, redis, dailyChatLimit](
                    const HttpRequest &request, HttpResponse *response
                )
                {
                    const auto owner = app::authenticatedUser(*sessions, request, *response);
                    regenerateLastReply(
                        request, *response, pool, owner, models, useOutbox, redis, dailyChatLimit
                    );
                }
            )
        );
}
} // namespace http::chat
