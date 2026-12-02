#pragma once

#include "http/HttpServer.h"

#include <nlohmann/json.hpp>

#include <charconv>
#include <cstdint>
#include <stdexcept>
#include <string>

namespace http::db
{
class DbConnectionPool;
}

namespace http::app
{
using Json = nlohmann::json;

class ApiError : public std::runtime_error
{
public:
    ApiError(HttpResponse::HttpStatusCode status, const std::string &message)
        : std::runtime_error(message), status_(status)
    {
    }
    HttpResponse::HttpStatusCode status() const noexcept
    {
        return status_;
    }

private:
    HttpResponse::HttpStatusCode status_;
};

inline void reply(HttpResponse &response, HttpResponse::HttpStatusCode status, const Json &body)
{
    response.setStatusCode(status);
    response.setContentType("application/json; charset=utf-8");
    response.addHeader("Cache-Control", "no-store");
    response.setBody(body.dump());
}

inline std::uint64_t unsignedValue(const std::string &text, std::uint64_t max)
{
    std::uint64_t result = 0;
    const auto end = text.data() + text.size();
    const auto parse = std::from_chars(text.data(), end, result);
    if (parse.ec != std::errc{} || parse.ptr != end || result > max)
    {
        throw ApiError(HttpResponse::k400BadRequest, "Invalid numeric parameter");
    }
    return result;
}

inline Json readObject(const HttpRequest &request)
{
    auto data = Json::parse(request.getBody(), nullptr, false);
    if (!data.is_object())
    {
        throw ApiError(HttpResponse::k400BadRequest, "Expected a JSON object");
    }
    return data;
}

inline std::string textField(const Json &data, const char *key, std::size_t min, std::size_t max)
{
    const auto match = data.find(key);
    if (match == data.end() || !match->is_string())
    {
        throw ApiError(HttpResponse::k400BadRequest, std::string("Expected string field ") + key);
    }
    const auto &value = match->get_ref<const std::string &>();
    if (value.size() < min || value.size() > max || value.find('\0') != std::string::npos)
    {
        throw ApiError(
            HttpResponse::k400BadRequest, std::string("Invalid size or value for ") + key
        );
    }
    return value;
}

inline HttpServer::HttpCallback api(HttpServer::HttpCallback handler)
{
    return [handler = std::move(handler)](const HttpRequest &request, HttpResponse *response)
    {
        try
        {
            handler(request, response);
        }
        catch (const ApiError &error)
        {
            const Json body{{"error", error.what()}};
            if (response->eventStreamStarted())
            {
                response->setStatusCode(error.status());
                response->sendEvent(
                    "error", Json{{"error", error.what()}, {"status", error.status()}}.dump()
                );
            }
            else
            {
                reply(*response, error.status(), body);
            }
        }
    };
}

inline std::string authenticatedUser(
    session::SessionManager &sessions, const HttpRequest &request, HttpResponse &response
)
{
    const auto identity = sessions.findSession(request, response);
    const auto user = identity ? identity->getValue("user_id") : std::nullopt;
    if (!user)
    {
        throw ApiError(HttpResponse::k401Unauthorized, "Sign in required");
    }
    return *user;
}

bool registerAccountRoutes(
    HttpServer &server, db::DbConnectionPool &pool, std::string inviteCode = {}
);
} // namespace http::app
