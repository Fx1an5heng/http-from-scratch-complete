#include "ApiPolicy.h"
#include "Api.h"
#include "http/HttpField.h"

#include <algorithm>
#include <string_view>

namespace http::app
{
namespace
{
using Status = HttpResponse;
constexpr auto kMethods = "GET, HEAD, POST, PATCH, DELETE, OPTIONS";

// 剥掉前后空格和'/t'
std::string_view trim(std::string_view value)
{
    const auto start = value.find_first_not_of(" \t");
    if (start == std::string_view::npos)
    {
        return {};
    }
    return value.substr(start, value.find_last_not_of(" \t") - start + 1);
}

bool allowedHeaders(std::string_view list)
{
    if (list.empty())
    {
        return true;
    }
    for (;;)
    {
        const auto comma = list.find(',');
        const auto header = field::lowerName(std::string(trim(list.substr(0, comma))));
        if (header != "accept" && header != "content-type")
        {
            return false;
        }
        if (comma == std::string_view::npos)
        {
            return true;
        }
        list.remove_prefix(comma + 1);
    }
}

bool apiPath(const HttpRequest &request)
{
    return request.path().compare(0, 5, "/api/") == 0;
}

class ApiPolicy final : public middleware::Middleware
{
public:
    explicit ApiPolicy(std::vector<std::string> origins) : origins_(std::move(origins))
    {
    }

    bool before(HttpRequest &request, HttpResponse &response) override
    {
        if (!apiPath(request))
        {
            return true;
        }
        const auto origin = request.getHeader("Origin");
        if (request.hasHeader("Origin") && !allowedOrigin(origin))
        {
            reply(response, Status::k403Forbidden, {{"error", "Origin is not allowed"}});
            return false;
        }
        if (request.method() == HttpRequest::kOptions)
        {
            preflight(request, response, origin);
            return false;
        }

        // SSE sends its headers inside the handler, before middleware unwinds.
        corsHeaders(response, origin, false);
        if (request.method() != HttpRequest::kPost && request.method() != HttpRequest::kPatch)
        {
            return true;
        }
        const auto type = request.getHeader("Content-Type");
        if (field::lowerName(std::string(trim(std::string_view(type).substr(0, type.find(';'))))) !=
            "application/json")
        {
            reply(response, Status::k415UnsupportedMediaType, {{"error", "Send application/json"}});
            return false;
        }
        return true;
    }

    void after(const HttpRequest &request, HttpResponse &response) override
    {
        if (apiPath(request) && !response.eventStreamStarted())
        {
            corsHeaders(
                response, request.getHeader("Origin"), request.method() == HttpRequest::kOptions
            );
        }
    }

private:
    bool allowedOrigin(const std::string &origin) const
    {
        return std::find(origins_.begin(), origins_.end(), origin) != origins_.end();
    }

    void corsHeaders(HttpResponse &response, const std::string &origin, bool preflight) const
    {
        response.addHeader(
            "Vary",
            preflight ? "Origin, Access-Control-Request-Method, Access-Control-Request-Headers"
                      : "Origin"
        );
        if (!allowedOrigin(origin))
        {
            return;
        }
        response.addHeader("Access-Control-Allow-Origin", origin);
        response.addHeader("Access-Control-Allow-Credentials", "true");
        response.addHeader("Access-Control-Expose-Headers", "Retry-After, X-Request-ID");
    }

    static void
    preflight(const HttpRequest &request, HttpResponse &response, const std::string &origin)
    {
        const auto method = request.getHeader("Access-Control-Request-Method");
        // 普通 OPTIONS 探测
        if (origin.empty() && method.empty() &&
            !request.hasHeader("Access-Control-Request-Headers"))
        {
            response.setStatusCode(Status::k204NoContent);
            response.addHeader("Allow", kMethods);
            return;
        }
        // CORS 预检三道校验
        if (origin.empty() ||
            (method != "GET" && method != "HEAD" && method != "POST" && method != "PATCH" &&
             method != "DELETE") ||
            !allowedHeaders(request.getHeader("Access-Control-Request-Headers")))
        {
            reply(response, Status::k403Forbidden, {{"error", "CORS preflight rejected"}});
            return;
        }
        response.setStatusCode(Status::k204NoContent);
        response.addHeader("Access-Control-Allow-Methods", kMethods);
        response.addHeader("Access-Control-Allow-Headers", "Accept, Content-Type");
        response.addHeader("Access-Control-Max-Age", "600");
    }

    const std::vector<std::string> origins_;
};
} // namespace

bool registerApiPolicy(HttpServer &server, std::vector<std::string> origins)
{
    return server.addMiddleware(std::make_shared<ApiPolicy>(std::move(origins)));
}
} // namespace http::app
