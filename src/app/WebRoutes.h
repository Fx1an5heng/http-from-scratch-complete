#pragma once

#include <string>

namespace http
{
class HttpServer;
}

namespace http::app
{
bool registerWebRoutes(HttpServer &server, const std::string &root);
}
