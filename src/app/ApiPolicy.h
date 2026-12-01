#pragma once

#include <string>
#include <vector>

namespace http
{
class HttpServer;

namespace app
{
bool registerApiPolicy(HttpServer &server, std::vector<std::string> origins);
}
} // namespace http
