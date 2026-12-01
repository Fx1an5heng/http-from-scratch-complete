
#include "db/DbConnectionPool.h"

#include <cassert>
#include <chrono>
#include <cppconn/resultset.h>
#include <cstdlib>
#include <iostream>
#include <thread>
#include <utility>

#ifdef NDEBUG
#error "Please build this test in Debug mode (assert must be enabled)"
#endif

using http::db::DbConnectionPool;
using http::db::DbPoolConfig;

int main()
{
    // 从环境变量读取测试账号，不把密码写进源码。
    const char *host = std::getenv("MYSQL_TEST_HOST");
    if (!host) { host = "tcp://127.0.0.1:3306"; }
    const char *user = std::getenv("MYSQL_TEST_USER");
    const char *password = std::getenv("MYSQL_TEST_PASSWORD");

    if (!user || !password)
    {
        std::cerr << "Missing MySQL credentials\n";
        return 77;
    }

    // 固定容量为 1：整个池最多只能借出一条连接。
    DbPoolConfig config{host, user, password, 1};

    DbConnectionPool pool(config);

    // =================================================
    // 测试 1：容量限制、超时等待、归还后再次借出
    // =================================================

    // A 借走池里唯一的连接 C1。
    auto a = pool.acquireFor(std::chrono::milliseconds{100});

    assert(a);
    assert(a->ping());

    // C1 还没归还，第二次借用应当超时，返回空 Lease。
    auto b = pool.acquireFor(std::chrono::milliseconds{80});

    assert(!b);

    // A 归还 C1，此后连接应当可以再次借出。
    a.release();

    auto c = pool.acquireFor(std::chrono::milliseconds{100});

    assert(c);
    assert(c->ping());

    std::cout << "[1/5] Capacity and reacquire passed\n";

    // =================================================
    // 测试 2：另一个线程最终能够借到归还的连接
    // =================================================

    bool workerAcquired = false;

    std::thread worker(
        [&]
        {
            // 此时主线程还持有 C1，worker 最多等待 2 秒。
            auto borrowed = pool.acquireFor(std::chrono::seconds{2});

            workerAcquired = static_cast<bool>(borrowed);

            // borrowed 离开作用域时自动归还。
        });

    // 给 worker 一个先运行的机会。
    std::this_thread::sleep_for(std::chrono::milliseconds{50});

    // 主线程归还 C1，worker 应当最终借到连接。
    c.release();

    // 等待 worker 结束，再读取 workerAcquired。
    worker.join();

    assert(workerAcquired);

    std::cout << "[2/5] Cross-thread acquire passed\n";

    // =================================================
    // 测试 3：连接池关闭后禁止继续借出连接
    // =================================================

    auto held = pool.acquireFor(std::chrono::milliseconds{100});

    assert(held);

    // 关闭时 C1 仍被 held 借出。
    pool.close();

    // 关闭后，即使申请连接，也必须失败。
    auto denied = pool.acquireFor(std::chrono::milliseconds{100});

    assert(!denied);

    // 此时归还 C1，应销毁连接，而不是放回已关闭的池。
    held.release();

    std::cout << "[3/5] Close behavior passed\n";

    // =================================================
    // 测试 4：Pool 先析构，Lease 后释放
    // =================================================

    DbConnectionPool::Lease late;

    {
        DbConnectionPool temporary(config);

        late = temporary.acquireFor(std::chrono::milliseconds{100});

        assert(late);

        // 离开这个作用域时，temporary 会先析构。
        // 但是 late 还持有 C1 和共享的 State。
    }

    // Pool 已经不存在，但 State 仍由 late 保持存活。
    // release() 应安全销毁 C1，不能访问悬空 Pool 指针。
    late.release();

    assert(!late);

    std::cout << "[4/5] Late lease release passed\n";

    // =================================================
    // 测试 5：非空 Lease 的移动赋值
    // =================================================

    // 这次创建两条连接，分别交给 first、second。
    DbPoolConfig twoConfig = config;
    twoConfig.capacity = 2;

    DbConnectionPool twoPool(twoConfig);

    auto first = twoPool.acquireFor(std::chrono::milliseconds{100});

    auto second = twoPool.acquireFor(std::chrono::milliseconds{100});

    assert(first);
    assert(second);

    // second 原本持有 C2，first 持有 C1。
    // 移动赋值时，second 必须先归还 C2，再接管 C1。
    second = std::move(first);

    assert(!first);
    assert(second);

    // 如果 C2 被正确归还，这次就能重新借到它。
    auto spare = twoPool.acquireFor(std::chrono::milliseconds{100});

    assert(spare);
    assert(spare->ping());

    std::cout << "[5/5] Lease move assignment passed\n";

    // 测试 6：通过连接池执行参数化 SQL
    {
        // ? 表示一个等待绑定的参数。
        auto stmt = spare->prepare("SELECT ? + 1 AS answer");

        // 把第 1 个 ? 绑定为整数 41。
        stmt->setInt(1, 41);

        // 执行 SELECT，并接管结果集。
        std::unique_ptr<sql::ResultSet> result(stmt->executeQuery());

        // 将游标移动到第一行。
        bool hasRow = result->next();
        assert(hasRow);

        // 读取第一列：41 + 1 = 42。
        int answer = result->getInt(1);
        assert(answer == 42);
    }

    std::cout << "[6/6] Prepared SQL query passed\n";

    // =================================================
    // 测试 7：连接被外部断开后，连接池应自动淘汰并重建替换
    // =================================================
    std::uint64_t victimId;
    {
        auto stmt = spare->prepare("SELECT CONNECTION_ID()");
        std::unique_ptr<sql::ResultSet> result(stmt->executeQuery());
        assert(result->next());
        victimId = result->getUInt64(1);
    }
    {
        auto terminate = second->prepare("KILL CONNECTION " + std::to_string(victimId));
        terminate->execute();
    }
    assert(!spare->ping());
    spare.release();
    auto replacement = twoPool.acquireFor(std::chrono::milliseconds{500});
    assert(replacement && replacement->ping());
    std::cout << "[7/7] Lost connection replaced\n";

    std::cout << "All DbConnectionPool tests passed!\n";

    return 0;
}