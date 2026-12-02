#include "db/DbConnection.h"

#include <cppconn/connection.h>
#include <cppconn/exception.h>
#include <cppconn/resultset.h>
#include <cppconn/statement.h>
#include <mysql_driver.h>

#include <memory>
#include <stdexcept>

namespace http::db
{
namespace
{
sql::mysql::MySQL_Driver *initializedDriver()
{
    static auto *driver = sql::mysql::get_mysql_driver_instance();
    struct ThreadSetup
    {
        sql::mysql::MySQL_Driver *driver;
        explicit ThreadSetup(sql::mysql::MySQL_Driver *owner) : driver(owner)
        {
            driver->threadInit();
        }
        ~ThreadSetup()
        {
            driver->threadEnd();
        }
    };
    thread_local ThreadSetup onThisThread(driver);
    return driver;
}
} // namespace

DbConnection::DbConnection(
    const std::string &host, const std::string &user, const std::string &password
)
{
    sql::ConnectOptionsMap options;
    options["hostName"] = sql::SQLString(host);
    options["userName"] = sql::SQLString(user);
    options["password"] = sql::SQLString(password);
    options["OPT_CONNECT_TIMEOUT"] = 2;
    options["OPT_READ_TIMEOUT"] = 5;
    options["OPT_WRITE_TIMEOUT"] = 5;
    conn_.reset(initializedDriver()->connect(options));

    // 建立真实 MySQL 连接后，设置当前连接的字符集。
    std::unique_ptr<sql::Statement> stmt(conn_->createStatement());
    stmt->execute("SET NAMES utf8mb4");
}

bool DbConnection::ping()
{
    if (!conn_)
    {
        return false;
    }
    try
    {
        initializedDriver();
        std::unique_ptr<sql::Statement> stmt(conn_->createStatement());
        std::unique_ptr<sql::ResultSet> result(stmt->executeQuery("SELECT 1"));
        return result->next() && result->getInt(1) == 1;
    }
    catch (const sql::SQLException &)
    {
        return false;
    }
}

std::unique_ptr<sql::PreparedStatement> DbConnection::prepare(const std::string &sql)
{
    initializedDriver();
    return std::unique_ptr<sql::PreparedStatement>(conn_->prepareStatement(sql));
}

void DbConnection::beginTransaction()
{
    initializedDriver();
    if (!conn_->getAutoCommit())
    {
        throw std::logic_error("Transaction already active");
    }
    conn_->setAutoCommit(false);
}

void DbConnection::commitTransaction()
{
    initializedDriver();
    if (conn_->getAutoCommit())
    {
        throw std::logic_error("No active managed transaction");
    }

    // 先提交事务，再恢复自动提交。
    conn_->commit();
    conn_->setAutoCommit(true);
}

void DbConnection::rollbackTransaction()
{
    initializedDriver();
    if (conn_->getAutoCommit())
    {
        throw std::logic_error("No active managed transaction");
    }

    // 先撤销事务，再恢复自动提交。
    conn_->rollback();
    conn_->setAutoCommit(true);
}

bool DbConnection::resetForReuse() noexcept
{
    try
    {
        initializedDriver();
        if (!conn_)
        {
            return false;
        }

        // 上个借用者可能留下了未提交事务。
        if (!conn_->getAutoCommit())
        {
            // 必须先回滚，不能直接 setAutoCommit(true)。
            conn_->rollback();
            conn_->setAutoCommit(true);
        }

        // 再确认连接仍能正常执行 SQL。
        return ping();
    }
    catch (...)
    {
        // 无法确认状态安全，不能交给下一位借用者。
        return false;
    }
}
} // namespace http::db
