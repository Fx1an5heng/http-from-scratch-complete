#include "session/Session.h"

#include <cassert>
#include <chrono>
#include <iostream>
#include <thread>

using http::session::Session;

int main()
{
    Session session("test-session", std::chrono::seconds(1));

    assert(session.id() == "test-session");

    // 新建会话，还没有数据
    assert(!session.getValue("user_id").has_value());

    session.setValue("user_id", "100");

    auto id = session.getValue("user_id");

    assert(id.has_value());
    assert(*id == "100");

    session.removeValue("user_id");

    assert(!session.getValue("user_id").has_value());

    // 过期前可以续期
    assert(session.tryRefresh());

    // 等待超过一秒
    std::this_thread::sleep_for(std::chrono::milliseconds(1200));

    assert(session.isExpired());

    // 已经过期，不能重新激活
    assert(!session.tryRefresh());

    assert(session.isExpired());

    std::cout << "Session tests passed!\n";
    return 0;
}