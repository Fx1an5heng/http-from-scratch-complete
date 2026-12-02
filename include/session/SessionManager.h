#pragma once

#include "http/HttpRequest.h"
#include "http/HttpResponse.h"
#include "session/SessionStorage.h"

#include <chrono>
#include <memory>
#include <string>
#include <unordered_map>

namespace http::session
{
class SessionManager
{
public:
    explicit SessionManager(
        std::unique_ptr<SessionStorage> storage,
        std::chrono::seconds ttl = std::chrono::seconds(3600),
        bool secureCookie = false
    );

    // 查询并续期已有会话，不自动创建
    std::shared_ptr<Session> findSession(const HttpRequest &request, HttpResponse &response);

    // 创建新会话，并轮换旧会话 ID
    std::shared_ptr<Session> createSession(
        const HttpRequest &request,
        HttpResponse &response,
        const std::unordered_map<std::string, std::string> &values = {}
    );

    // 销毁会话，并通知客户端删除 Cookie
    void destroySession(const HttpRequest &request, HttpResponse &response);

private:
    static std::string getSessionIdFromCookie(const HttpRequest &request);

    static std::string generateSessionId();

    void setSessionCookie(const std::string &sessionId, HttpResponse &response) const;

    void clearSessionCookie(HttpResponse &response) const;

    std::unique_ptr<SessionStorage> storage_;
    std::chrono::seconds ttl_;
    bool secureCookie_;
};
} // namespace http::session
