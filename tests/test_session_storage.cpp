#include "session/SessionStorage.h"

#include <cassert>
#include <chrono>
#include <iostream>
#include <memory>
#include <stdexcept>
#include <thread>

using namespace http::session;

void testStorageLifecycle()
{
    MemorySessionStorage storage;
    auto tom = std::make_shared<Session>("s123456", std::chrono::seconds(60));
    tom->setValue("user_id", "100");

    // 第一次请求：保存
    storage.save(tom);
    bool rejectedDuplicate = false;
    try
    {
        storage.save(std::make_shared<Session>("s123456", std::chrono::seconds(60)));
    }
    catch (const std::logic_error &)
    {
        rejectedDuplicate = true;
    }
    assert(rejectedDuplicate);

    // 第二次请求：根据 ID 找回
    auto loaded = storage.load("s123456");
    assert(loaded != nullptr);

    // 两个 shared_ptr 指向同一个 Session
    assert(loaded == tom);
    auto userId = loaded->getValue("user_id");
    assert(userId.has_value());
    assert(*userId == "100");

    // 删除存储记录
    storage.remove("s123456");

    // 之后的新查询已经找不到
    assert(storage.renew("s123456") == nullptr);

    // 但先前取得的 shared_ptr 仍然持有对象
    assert(loaded->getValue("user_id").has_value());
}

void testExpiredSession()
{
    MemorySessionStorage storage;
    auto session = std::make_shared<Session>("expired-session", std::chrono::seconds(1));
    storage.save(session);
    std::this_thread::sleep_for(std::chrono::milliseconds(1200));

    // 会话已过期，load 不应该返回它
    auto loaded = storage.load("expired-session");
    assert(loaded == nullptr);
    assert(session->isExpired());
}

int main()
{
    testStorageLifecycle();
    testExpiredSession();
    std::cout << "SessionStorage tests passed!\n";
    return 0;
}
