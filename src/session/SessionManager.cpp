#include "session/SessionManager.h"

#include <array>
#include <cerrno>
#include <cstdint>
#include <stdexcept>
#include <string>
#include <system_error>
#include <utility>

#include <sys/random.h>

namespace http::session
{
SessionManager::SessionManager(
    std::unique_ptr<SessionStorage> storage, std::chrono::seconds ttl, bool secureCookie
)
    : storage_(std::move(storage)), ttl_(ttl), secureCookie_(secureCookie)
{
    if (!storage_)
    {
        throw std::invalid_argument("SessionManager requires storage");
    }
    if (ttl_ <= std::chrono::seconds::zero())
    {
        throw std::invalid_argument("Session TTL must be positive");
    }
}

std::string SessionManager::generateSessionId()
{
    std::array<unsigned char, 32> bytes{};
    std::size_t filled = 0;
    while (filled < bytes.size())
    {
        ssize_t n = ::getrandom(bytes.data() + filled, bytes.size() - filled, 0);
        if (n < 0)
        {
            if (errno == EINTR)
            {
                continue;
            }
            throw std::system_error(errno, std::generic_category(), "getrandom failed");
        }
        if (n == 0)
        {
            throw std::runtime_error("getrandom returned zero bytes");
        }
        filled += static_cast<std::size_t>(n);
    }
    constexpr char hex[] = "0123456789abcdef";
    std::string id;
    id.reserve(bytes.size() * 2);
    for (unsigned char byte : bytes)
    {
        id.push_back(hex[byte >> 4]);
        id.push_back(hex[byte & 0x0F]);
    }
    return id;
}

std::string SessionManager::getSessionIdFromCookie(const HttpRequest &request)
{
    const std::string cookie = request.getHeader("Cookie");
    std::string sessionId;
    bool found = false;
    std::size_t pos = 0;
    while (pos < cookie.size())
    {
        std::size_t end = cookie.find(';', pos);
        if (end == std::string::npos)
        {
            end = cookie.size();
        }
        std::string part = cookie.substr(pos, end - pos);
        std::size_t first = part.find_first_not_of(" \t");
        if (first != std::string::npos)
        {
            std::size_t last = part.find_last_not_of(" \t");
            part = part.substr(first, last - first + 1);
            std::size_t equal = part.find('=');
            if (equal != std::string::npos && part.substr(0, equal) == "sessionId")
            {
                if (found)
                {
                    return {};
                }
                found = true;
                sessionId = part.substr(equal + 1);
            }
        }
        if (end == cookie.size())
        {
            break;
        }
        pos = end + 1;
    }
    if (!found || sessionId.size() != 64)
    {
        return {};
    }
    for (char c : sessionId)
    {
        bool valid = (c >= '0' && c <= '9') || (c >= 'a' && c <= 'f');
        if (!valid)
        {
            return {};
        }
    }
    return sessionId;
}

void SessionManager::setSessionCookie(const std::string &sessionId, HttpResponse &response) const
{
    std::string cookie = "sessionId=" + sessionId + "; Path=/" +
        "; Max-Age=" + std::to_string(ttl_.count()) + "; HttpOnly" + "; SameSite=Lax";
    if (secureCookie_)
    {
        cookie += "; Secure";
    }
    response.addHeader("Set-Cookie", cookie);
}

void SessionManager::clearSessionCookie(HttpResponse &response) const
{
    std::string cookie = "sessionId=; Path=/; Max-Age=0; HttpOnly; SameSite=Lax";
    if (secureCookie_)
    {
        cookie += "; Secure";
    }
    response.addHeader("Set-Cookie", cookie);
}

std::shared_ptr<Session> SessionManager::createSession(
    const HttpRequest &request,
    HttpResponse &response,
    const std::unordered_map<std::string, std::string> &values
)
{
    const std::string oldId = getSessionIdFromCookie(request);
    const std::string newId = generateSessionId();
    auto session = std::make_shared<Session>(newId, ttl_);
    for (const auto &[key, value] : values)
    {
        session->setValue(key, value);
    }
    if (!oldId.empty() && oldId != newId)
    {
        storage_->remove(oldId);
    }
    storage_->save(session);
    setSessionCookie(newId, response);
    return session;
}

std::shared_ptr<Session>
SessionManager::findSession(const HttpRequest &request, HttpResponse &response)
{
    const std::string id = getSessionIdFromCookie(request);
    if (id.empty())
    {
        return nullptr;
    }
    auto session = storage_->renew(id);
    if (!session)
    {
        return nullptr;
    }
    setSessionCookie(id, response);
    return session;
}

void SessionManager::destroySession(const HttpRequest &request, HttpResponse &response)
{
    const std::string id = getSessionIdFromCookie(request);
    if (!id.empty())
    {
        storage_->remove(id);
    }
    clearSessionCookie(response);
}
} // namespace http::session
