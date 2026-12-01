#include "http/HttpResponse.h"

#include <cassert>
#include <iostream>
#include <stdexcept>
#include <string>

int main()
{
    http::HttpResponse response;

    // 1. 验证响应头大小写归一化（普通头覆盖，Set-Cookie 保留多条）和正文拼接
    response.setStatusCode(http::HttpResponse::k404NotFound);

    response.setBody("abc");

    response.addHeader("Content-Type", "text/plain");

    response.addHeader("content-type", "application/json");

    response.addHeader("Set-Cookie", "a=1; Path=/");

    response.addHeader("set-cookie", "b=2; Path=/");

    muduo::net::Buffer buf;

    response.appendToBuffer(&buf);

    const std::string wire = buf.retrieveAllAsString();

    assert(wire.find("HTTP/1.1 404 Not Found\r\n") == 0);

    assert(wire.find("content-type: application/json\r\n") != std::string::npos);

    assert(wire.find("text/plain") == std::string::npos);

    assert(wire.find("Set-Cookie: a=1; Path=/\r\n") != std::string::npos);

    assert(wire.find("Set-Cookie: b=2; Path=/\r\n") != std::string::npos);

    assert(wire.find("Content-Length: 3\r\n") != std::string::npos);

    assert(wire.find("\r\n\r\nabc") != std::string::npos);

    // 2. 验证禁止手动覆盖的协议控制头及 CRLF 注入会被拒绝
    auto mustReject = [&](const std::string &key, const std::string &value)
    {
        bool rejected = false;

        try
        {
            response.addHeader(key, value);
        }
        catch (const std::invalid_argument &)
        {
            rejected = true;
        }

        assert(rejected);
    };

    mustReject("Content-Length", "100");

    mustReject("connection", "keep-alive");

    mustReject("Transfer-Encoding", "chunked");

    mustReject("Bad Name", "value");

    mustReject("X-Test", "abc\r\ndef");

    std::cout << "HttpResponse test passed!\n";
}