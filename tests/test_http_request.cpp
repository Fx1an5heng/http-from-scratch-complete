#include "http/HttpRequest.h"

#include <algorithm>
#include <cassert>
#include <iostream>
#include <string>

int main()
{
    http::HttpRequest request;

    // 路径
    http::HttpRequest req;
    std::string path = "/user";
    req.setPath(path.data(), path.data() + path.size());

    // 查询参数
    std::string query = "id=100&name=tom";
    req.setQueryParameters(query.data(), query.data() + query.size());

    // 请求头
    req.addHeader("Host", "127.0.0.1:8080");

    // 请求体
    req.setBody("Hello");
    req.setContentLength(5);

    // 检查结果
    assert(req.path() == "/user");
    assert(req.getQueryParameters("id") == "100");
    assert(req.getQueryParameters("name") == "tom");
    assert(req.getHeader("Host") == "127.0.0.1:8080");
    assert(req.getBody() == "Hello");
    assert(req.contentLength() == 5);

    // 模拟收到一行HTTP请求
    std::string line = "GET /hello HTTP/1.1";

    const char *start = line.data();
    const char *end = start + line.size();

    // 找到第一个空格
    const char *space = std::find(start, end, ' ');

    // 解析GET
    bool ok = request.setMethod(start, space);

    assert(ok);
    assert(request.method() == http::HttpRequest::kGet);

    const std::string patch = "PATCH";
    assert(request.setMethod(patch.data(), patch.data() + patch.size()));
    assert(request.method() == http::HttpRequest::kPatch);

    const std::string del = "DELETE";
    assert(request.setMethod(del.data(), del.data() + del.size()));
    assert(request.method() == http::HttpRequest::kDelete);

    std::cout << "HttpRequest method test passed!\n";
}