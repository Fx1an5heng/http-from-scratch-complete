#include "DemoRoutes.h"
#include "db/DbConnectionPool.h"
#include "http/HttpServer.h"
#include "router/RouterHandler.h"

#include <chrono>
#include <cppconn/resultset.h>
#include <iostream>
#include <memory>
#include <stdexcept>
#include <string>

namespace http::app
{
namespace
{
class StatusLogger : public http::middleware::Middleware
{
public:
    bool before(http::HttpRequest &request, http::HttpResponse &) override
    {
        std::cout << "[before] " << request.path() << '\n';
        return true;
    }

    void after(const http::HttpRequest &request, http::HttpResponse &response) override
    {
        std::cout << "[after] " << request.path()
                  << " status=" << static_cast<int>(response.statusCode()) << '\n';
    }
};

class UserDetailHandler : public http::router::RouterHandler
{
public:
    void handle(const http::HttpRequest &request, http::HttpResponse *response) override
    {
        std::string id = request.getPathParameters("id");
        response->setStatusCode(http::HttpResponse::k200Ok);
        response->setStatusMessage("OK");
        response->setContentType("text/plain");
        response->setBody("User ID: " + id + "\n");
    }
};

void getUsers(const http::HttpRequest &, http::HttpResponse *response)
{
    response->setStatusCode(http::HttpResponse::k200Ok);
    response->setStatusMessage("OK");
    response->setContentType("text/plain");
    response->setBody("Get users\n");
}

void createUser(const http::HttpRequest &request, http::HttpResponse *response)
{
    response->setStatusCode(http::HttpResponse::k200Ok);
    response->setStatusMessage("OK");
    response->setContentType("text/plain");
    response->setBody("Create user: " + request.getBody() + "\n");
}

void respondUnauthorized(http::HttpResponse *response)
{
    response->setStatusCode(http::HttpResponse::k401Unauthorized);
    response->setStatusMessage("Unauthorized");
    response->setContentType("text/plain");
    response->setBody("Unauthorized\n");
}

bool registerSessionDemoRoutes(http::HttpServer &server)
{
    auto *sessionManager = server.getSessionManager();
    if (sessionManager == nullptr)
    {
        std::cerr << "SessionManager setup failed\n";
        return false;
    }
    bool loginOk = server.Post(
        "/demo/login",
        [sessionManager](const http::HttpRequest &request, http::HttpResponse *response)
        {
            sessionManager->createSession(request, *response, {{"demo_user_id", "100"}});
            response->setStatusCode(http::HttpResponse::k200Ok);
            response->setStatusMessage("OK");
            response->setContentType("text/plain");
            response->setBody("Demo login: user 100\n");
        }
    );
    bool profileOk = server.Get(
        "/demo/profile",
        [sessionManager](const http::HttpRequest &request, http::HttpResponse *response)
        {
            auto session = sessionManager->findSession(request, *response);
            if (!session)
            {
                respondUnauthorized(response);
                return;
            }
            auto userId = session->getValue("demo_user_id");
            if (!userId.has_value())
            {
                respondUnauthorized(response);
                return;
            }
            response->setStatusCode(http::HttpResponse::k200Ok);
            response->setStatusMessage("OK");
            response->setContentType("text/plain");
            response->setBody("User ID: " + *userId + "\n");
        }
    );
    bool logoutOk = server.Post(
        "/demo/logout",
        [sessionManager](const http::HttpRequest &request, http::HttpResponse *response)
        {
            sessionManager->destroySession(request, *response);
            response->setStatusCode(http::HttpResponse::k200Ok);
            response->setStatusMessage("OK");
            response->setContentType("text/plain");
            response->setBody("Demo logout successful\n");
        }
    );
    return loginOk && profileOk && logoutOk;
}
} // namespace

bool registerDemoRoutes(HttpServer &server, db::DbConnectionPool &dbPool)
{
    if (!registerSessionDemoRoutes(server))
    {
        return false;
    }
    bool ok1 = server.Get("/users", getUsers); // 注册静态路由
    bool ok2 = server.Post("/users", createUser);
    if (!ok1 || !ok2)
    {
        std::cerr << "Route registration failed\n";
        return 1;
    }
    auto userHandler = std::make_shared<UserDetailHandler>();
    bool ok = server.addDynamicRoute(http::HttpRequest::kGet, "/users/:id", userHandler);
    if (!ok)
    {
        std::cerr << "UserHandler registration failed\n";
        return 1;
    }
    bool middlewareOk = server.addMiddleware(std::make_shared<StatusLogger>());
    if (!middlewareOk)
    {
        std::cerr << "Middleware registration failed\n";
        return 1;
    }
    bool dbOk = server.Get(
        "/db/conversations/count",
        [&dbPool](const http::HttpRequest &, http::HttpResponse *response)
        {
            // 1. 借连接。
            auto lease = dbPool.acquireFor(std::chrono::milliseconds{500});
            if (!lease)
            {
                throw std::runtime_error("MySQL pool timeout");
            }
            // 2. 执行查询。
            auto stmt = lease->prepare("SELECT COUNT(*) FROM ai_study.conversations");
            std::unique_ptr<sql::ResultSet> result(stmt->executeQuery());
            if (!result->next())
            {
                throw std::runtime_error("Empty SQL result");
            }
            auto count = result->getInt64(1);
            // 3. 填写响应。
            response->setStatusCode(http::HttpResponse::k200Ok);
            response->setStatusMessage("OK");
            response->setContentType("text/plain");
            response->setBody("Conversation count: " + std::to_string(count) + "\n");
        }
    );
    if (!dbOk)
    {
        std::cerr << "Database route registration failed\n";
        return 1;
    }
    return true;
}
} // namespace http::app
