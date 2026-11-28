
#include "db/DbConnectionPool.h"

#include <cppconn/exception.h>
#include <cppconn/resultset.h>

#include <cassert>
#include <chrono>
#include <cstdlib>
#include <exception>
#include <iostream>
#include <memory>
#include <string>

#ifdef NDEBUG
#error "Build this test with assert enabled"
#endif

using http::db::DbConnectionPool;
using http::db::DbPoolConfig;

using Lease = DbConnectionPool::Lease;

// 创建一段新对话。
// 注意：这里只执行一条 INSERT，不负责开启或提交事务。
void insertConversation(Lease &lease, const std::string &id)
{
    auto stmt = lease->prepare("INSERT INTO ai_study.conversations "
                               "(conversation_id, title) VALUES (?, ?)");

    stmt->setString(1, id);
    stmt->setString(2, "TCP 复习");

    int affected = stmt->executeUpdate();
    assert(affected == 1);
}

// 向指定对话中插入一条消息。
// 是否属于事务，取决于调用者当前使用的连接状态。
void insertMessage(Lease &lease, const std::string &id, int seq, const std::string &role,
    const std::string &content)
{
    auto stmt = lease->prepare("INSERT INTO ai_study.chat_messages "
                               "(conversation_id, seq_no, role, content) "
                               "VALUES (?, ?, ?, ?)");

    stmt->setString(1, id);
    stmt->setInt(2, seq);
    stmt->setString(3, role);
    stmt->setString(4, content);

    int affected = stmt->executeUpdate();
    assert(affected == 1);
}

// 查询指定对话是否已经保存。
int countConversations(Lease &lease, const std::string &id)
{
    auto stmt = lease->prepare("SELECT COUNT(*) FROM ai_study.conversations "
                               "WHERE conversation_id = ?");

    stmt->setString(1, id);

    std::unique_ptr<sql::ResultSet> result(stmt->executeQuery());

    // next() 必须先执行，才能读取当前行。
    bool hasRow = result->next();
    assert(hasRow);

    return result->getInt(1);
}

// 查询指定对话下的消息数量。
int countMessages(Lease &lease, const std::string &id)
{
    auto stmt = lease->prepare("SELECT COUNT(*) FROM ai_study.chat_messages "
                               "WHERE conversation_id = ?");

    stmt->setString(1, id);

    std::unique_ptr<sql::ResultSet> result(stmt->executeQuery());

    bool hasRow = result->next();
    assert(hasRow);

    return result->getInt(1);
}

int main()
{
    // 使用之前配置好的测试账户，不保存数据库密码。
    const char *host = std::getenv("MYSQL_TEST_HOST");
    if (!host) { host = "tcp://127.0.0.1:3306"; }
    const char *user = std::getenv("MYSQL_TEST_USER");
    const char *password = std::getenv("MYSQL_TEST_PASSWORD");

    if (!user || !password)
    {
        std::cerr << "Missing MySQL credentials\n";
        return 77;
    }

    try
    {
        // 池中只有一条连接 C1，便于追踪事务。
        DbPoolConfig config{host, user, password, 1};

        DbConnectionPool pool(config);

        auto lease = pool.acquireFor(std::chrono::milliseconds{500});

        assert(lease);

        // 使用不同的临时 ID，避免和已有测试记录冲突。
        const auto stamp = std::chrono::steady_clock::now().time_since_epoch().count();

        const std::string suffix = std::to_string(stamp);
        const std::string good = "ok_" + suffix;
        const std::string bad = "bad_" + suffix;
        const std::string abandoned = "abandoned_" + suffix;

        std::cout << "Test conversation: " << good << '\n';

        // ============================================
        // 测试 1：创建对话和首条消息，一起提交
        // ============================================

        lease->beginTransaction();

        try
        {
            insertConversation(lease, good);

            insertMessage(lease, good, 1, "user", "为什么 TCP 会发生粘包？");

            lease->commitTransaction();
        }
        catch (...)
        {
            // 任一步发生异常，都尽力撤销本次操作。
            try
            {
                lease->rollbackTransaction();
            }
            catch (const std::exception &e)
            {
                std::cerr << "Rollback also failed: " << e.what() << '\n';
            }

            // 保留原始异常，外层 main 统一报告失败。
            throw;
        }

        assert(countConversations(lease, good) == 1);
        assert(countMessages(lease, good) == 1);

        std::cout << "[1/4] Transaction commit passed\n";

        // ============================================
        // 测试 2：模拟 AI 回复稍后到达，单独写入
        // ============================================

        const std::string answer = "TCP 是字节流协议，不保留应用层消息边界。";

        insertMessage(lease, good, 2, "assistant", answer);

        assert(countMessages(lease, good) == 2);

        // 不仅检查行数，还要读取真正保存的回复内容。
        {
            auto stmt = lease->prepare("SELECT content FROM ai_study.chat_messages "
                                       "WHERE conversation_id = ? AND seq_no = ?");

            stmt->setString(1, good);
            stmt->setInt(2, 2);

            std::unique_ptr<sql::ResultSet> result(stmt->executeQuery());

            bool hasRow = result->next();
            assert(hasRow);

            std::string actual = result->getString(1).asStdString();

            assert(actual == answer);
        }

        std::cout << "[2/4] AI reply persisted\n";

        // ============================================
        // 测试 3：第二条 SQL 故意失败，整组回滚
        // ============================================

        bool checkRejected = false;

        lease->beginTransaction();

        try
        {
            // 第一条 INSERT 本来可以成功。
            insertConversation(lease, bad);

            // role = system 不满足表上的 CHECK 约束。
            insertMessage(lease, bad, 1, "system", "This message must be rejected");
        }
        catch (const sql::SQLException &e)
        {
            // MySQL 8.x 的 CHECK 约束违反错误码。
            checkRejected = (e.getErrorCode() == 3819);

            if (!checkRejected) { std::cerr << "Unexpected SQL error: " << e.what() << '\n'; }
        }

        // 无论第二条 SQL 是否失败，都不提交这个测试事务。
        lease->rollbackTransaction();

        assert(checkRejected);
        assert(countConversations(lease, bad) == 0);
        assert(countMessages(lease, bad) == 0);

        std::cout << "[3/4] Transaction rollback passed\n";

        // ============================================
        // 测试 4：业务忘记提交，连接归还时必须清理
        // ============================================

        lease->beginTransaction();

        insertConversation(lease, abandoned);
        insertMessage(lease, abandoned, 1, "user", "This message must not be committed");

        // 故意不 commit、不 rollback。
        lease.release();

        // 再次从同一个容量为 1 的池借连接。
        auto reused = pool.acquireFor(std::chrono::milliseconds{500});

        assert(reused);

        // 未提交的对话和消息必须都不存在。
        assert(countConversations(reused, abandoned) == 0);
        assert(countMessages(reused, abandoned) == 0);

        // 之前正确提交的数据不能受到影响。
        assert(countConversations(reused, good) == 1);
        assert(countMessages(reused, good) == 2);

        std::cout << "[4/4] Reuse cleanup passed\n";

        // ============================================
        // 测试收尾：删除本次正常提交的对话
        // ============================================

        {
            auto stmt = reused->prepare("DELETE FROM ai_study.conversations "
                                        "WHERE conversation_id = ?");

            stmt->setString(1, good);

            int affected = stmt->executeUpdate();
            assert(affected == 1);
        }

        // ON DELETE CASCADE 应自动删除该对话的两条消息。
        assert(countMessages(reused, good) == 0);

        std::cout << "Chat transaction tests passed!\n";
    }
    catch (const std::exception &e)
    {
        std::cerr << "Transaction test failed: " << e.what() << '\n';
        return 1;
    }

    return 0;
}
