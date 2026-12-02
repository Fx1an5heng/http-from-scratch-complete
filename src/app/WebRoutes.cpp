#include "WebRoutes.h"
#include "http/HttpServer.h"

#include <filesystem>
#include <fstream>
#include <iterator>
#include <stdexcept>
#include <string>

namespace http::app
{
bool registerWebRoutes(HttpServer &server, const std::string &root)
{
    const auto add = [&](const char *path, const char *file, const char *type)
    {
        const auto resource = std::filesystem::path(root) / file;
        std::ifstream stream(resource, std::ios::binary);
        if (!stream)
        {
            throw std::runtime_error(std::string("Missing web resource: ") + file);
        }
        const std::string body{std::istreambuf_iterator<char>(stream), {}};
        return server.Get(
            path,
            [body, type](const HttpRequest &, HttpResponse *response)
            {
                response->setContentType(type);
                response->addHeader("X-Content-Type-Options", "nosniff");
                response->addHeader("Cache-Control", "no-cache");
                response->addHeader(
                    "Content-Security-Policy",
                    "default-src 'self'; img-src 'self' blob:; media-src 'self' https:; "
                    "object-src 'none'; base-uri 'none'; frame-ancestors 'none'"
                );
                response->setBody(body);
            }
        );
    };
    return add("/", "index.html", "text/html; charset=utf-8") &&
        add("/app.css", "app.css", "text/css; charset=utf-8") &&
        add("/app.js", "app.js", "text/javascript; charset=utf-8") &&
        server.Get(
            "/favicon.ico",
            [](const HttpRequest &, HttpResponse *response)
            { response->setStatusCode(HttpResponse::k204NoContent); }
        );
}
} // namespace http::app
