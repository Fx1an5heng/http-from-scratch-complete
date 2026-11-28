#include "session/SessionManager.h"

#include <muduo/net/Buffer.h>

#include <cassert>
#include <chrono>
#include <iostream>
#include <memory>
#include <string>

using namespace http;
using namespace http::session;

std::string serialize(const HttpResponse &response)
{
    muduo::net::Buffer output;
    response.appendToBuffer(&output);
    return output.retrieveAllAsString();
}

std::string extractSessionId(const std::string &wire)
{
    const std::string marker = "Set-Cookie: sessionId=";

    auto begin = wire.find(marker);
    assert(begin != std::string::npos);

    begin += marker.size();

    auto end = wire.find(';', begin);
    assert(end != std::string::npos);

    return wire.substr(begin, end - begin);
}

void testSessionManagerLifecycle()
{
    SessionManager manager(std::make_unique<MemorySessionStorage>(), std::chrono::seconds(3600));

    // 第一次请求：模拟业务已经验证 Tom 登录成功
    HttpRequest loginRequest;
    HttpResponse loginResponse;

    auto created = manager.createSession(loginRequest, loginResponse);

    assert(created != nullptr);

    created->setValue("user_id", "100");

    std::string firstWire = serialize(loginResponse);
    std::string id = extractSessionId(firstWire);

    assert(id.size() == 64);
    assert(created->id() == id);

    // 第二次请求：模拟浏览器携带 Cookie
    HttpRequest profileRequest;

    assert(profileRequest.addHeader("Cookie", "theme=dark; sessionId=" + id + "; lang=zh"));

    HttpResponse profileResponse;

    auto loaded = manager.findSession(profileRequest, profileResponse);

    assert(loaded != nullptr);
    assert(loaded == created);

    auto userId = loaded->getValue("user_id");

    assert(userId.has_value());
    assert(*userId == "100");

    // 成功恢复会话后，服务端重新设置 Cookie
    std::string secondWire = serialize(profileResponse);

    assert(secondWire.find("Set-Cookie: sessionId=" + id + ";") != std::string::npos);

    // 验证不会错误识别名称相似的 Cookie
    HttpRequest wrongRequest;

    assert(wrongRequest.addHeader("Cookie", "fake_sessionId=" + id));

    HttpResponse wrongResponse;

    assert(manager.findSession(wrongRequest, wrongResponse) == nullptr);

    // 第三次请求：退出登录
    HttpResponse logoutResponse;

    manager.destroySession(profileRequest, logoutResponse);

    std::string logoutWire = serialize(logoutResponse);

    assert(logoutWire.find("Max-Age=0") != std::string::npos);

    // 退出后，旧 ID 再也不能恢复
    HttpResponse afterLogoutResponse;

    assert(manager.findSession(profileRequest, afterLogoutResponse) == nullptr);
}

int main()
{
    testSessionManagerLifecycle();

    std::cout << "SessionManager tests passed!\n";

    return 0;
}