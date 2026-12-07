#include "Api.h"
#include "db/DbConnectionPool.h"

#include <argon2.h>
#include <cppconn/exception.h>
#include <cppconn/resultset.h>
#include <openssl/crypto.h>
#include <openssl/rand.h>

#include <algorithm>
#include <array>
#include <chrono>
#include <memory>
#include <string_view>

namespace http::app
{
namespace
{
using Status = HttpResponse;
using Pool = db::DbConnectionPool;

std::string hashPassword(std::string_view password)
{
    std::array<unsigned char, 16> salt;
    if (RAND_bytes(salt.data(), salt.size()) != 1)
    {
        throw std::runtime_error("Password salt generation failed");
    }
    std::array<char, 128> encoded{};
    const auto code = argon2id_hash_encoded(
        2,//2轮
        19456,//19MiB,防止人暴力破解
        1,//单线程
        password.data(),
        password.size(),
        salt.data(),
        salt.size(),
        32,//输出摘要
        encoded.data(),
        encoded.size()
    );
    if (code != ARGON2_OK)
    {
        throw std::runtime_error("Password hashing failed");
    }
    return encoded.data();
}

std::pair<std::string, std::string> credentialsFrom(const Json &data)
{
    auto username = textField(data, "username", 3, 32);
    auto password = textField(data, "password", 8, 128);
    const auto valid = [](char c)
    {
        return (c >= 'a' && c <= 'z') || (c >= '0' && c <= '9') || c == '_';
    };
    if (!std::all_of(username.begin(), username.end(), valid))
    {
        throw ApiError(
            Status::k400BadRequest, "Username must use lowercase letters, digits or underscores"
        );
    }
    return {std::move(username), std::move(password)};
}

std::pair<std::string, std::string> credentials(const HttpRequest &request)
{
    return credentialsFrom(readObject(request));
}

bool constantTimeEquals(std::string_view a, std::string_view b)
{
    return a.size() == b.size() && CRYPTO_memcmp(a.data(), b.data(), a.size()) == 0;
}

Pool::Lease acquire(Pool &pool)
{
    auto lease = pool.acquireFor(std::chrono::milliseconds(500));
    if (!lease)
    {
        throw ApiError(Status::k503ServiceUnavailable, "Database temporarily unavailable");
    }
    return lease;
}
} // namespace

bool registerAccountRoutes(HttpServer &server, Pool &pool, std::string inviteCode)
{
    auto *sessions = server.getSessionManager();
    if (!sessions)
    {
        throw std::logic_error("Account routes require a session manager");
    }
    // Verify against a real Argon2id digest even when the account lookup misses.
    auto dummyHash = hashPassword("");
    const bool inviteRequired = !inviteCode.empty();
    return server.Get(
               "/api/auth-config",
               api([inviteRequired](const HttpRequest &, HttpResponse *response)
                   { reply(*response, Status::k200Ok, {{"invite_required", inviteRequired}}); })
           ) &&
        server.Post(
            "/api/register",
            api(
                [&pool,
                 inviteCode =
                     std::move(inviteCode)](const HttpRequest &request, HttpResponse *response)
                {
                    const auto data = readObject(request);
                    if (!inviteCode.empty())
                    {
                        const auto field = data.find("invite_code");
                        if (field == data.end() || !field->is_string() ||
                            !constantTimeEquals(field->get_ref<const std::string &>(), inviteCode))
                        {
                            throw ApiError(Status::k403Forbidden, "Invalid invite code");
                        }
                    }
                    const auto [username, password] = credentialsFrom(data);
                    const auto hash = hashPassword(password);
                    auto lease = acquire(pool);
                    auto stmt = lease->prepare(
                        "INSERT INTO ai_study.users (username, password_hash) VALUES (?, ?)"
                    );
                    stmt->setString(1, username);
                    stmt->setString(2, hash);
                    try
                    {
                        stmt->executeUpdate();
                    }
                    catch (const sql::SQLException &error)
                    {
                        if (error.getErrorCode() != 1062)
                        {
                            throw;
                        }
                        throw ApiError(Status::k409Conflict, "Username is already registered");
                    }
                    reply(*response, Status::k201Created, {{"username", username}});
                }
            )
        ) &&
        server.Post(
            "/api/login",
            api(
                [&pool, sessions, dummyHash = std::move(dummyHash)](
                    const HttpRequest &request, HttpResponse *response
                )
                {
                    const auto [username, password] = credentials(request);
                    std::string userId;
                    std::string hash = dummyHash;
                    {
                        auto lease = acquire(pool);
                        auto stmt = lease->prepare(
                            "SELECT user_id, password_hash FROM "
                            "ai_study.users WHERE username = ?"
                        );
                        stmt->setString(1, username);
                        std::unique_ptr<sql::ResultSet> result(stmt->executeQuery());
                        if (result->next())
                        {
                            userId = std::to_string(result->getUInt64(1));
                            hash = result->getString(2).asStdString();
                        }
                    }
                    const int code =
                        argon2id_verify(hash.c_str(), password.data(), password.size());
                    if (code != ARGON2_OK && code != ARGON2_VERIFY_MISMATCH)
                    {
                        throw std::runtime_error("Password verification failed");
                    }
                    if (code == ARGON2_VERIFY_MISMATCH || userId.empty())
                    {
                        throw ApiError(Status::k401Unauthorized, "Invalid username or password");
                    }
                    sessions->createSession(
                        request, *response, {{"user_id", userId}, {"username", username}}
                    );
                    reply(*response, Status::k200Ok, {{"username", username}});
                }
            )
        ) &&
        server.Get(
            "/api/me",
            api(
                [sessions](const HttpRequest &req, HttpResponse *resp)
                {
                    auto identity = sessions->findSession(req, *resp);
                    auto username = identity ? identity->getValue("username") : std::nullopt;
                    if (!username)
                    {
                        throw ApiError(Status::k401Unauthorized, "Sign in required");
                    }
                    reply(*resp, Status::k200Ok, {{"username", *username}});
                }
            )
        ) &&
        server.Post(
            "/api/logout",
            api(
                [sessions](const HttpRequest &req, HttpResponse *resp)
                {
                    sessions->destroySession(req, *resp);
                    reply(*resp, Status::k200Ok, {{"signed_out", true}});
                }
            )
        );
}
} // namespace http::app
