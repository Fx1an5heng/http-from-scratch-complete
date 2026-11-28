#pragma once

#include <cppconn/connection.h>
#include <cppconn/prepared_statement.h>

#include <memory>
#include <string>

namespace http::db
{

class DbConnection
{
  public:
    DbConnection(const std::string &host, const std::string &user, const std::string &password);

    ~DbConnection() = default;

    DbConnection(const DbConnection &) = delete;
    DbConnection &operator=(const DbConnection &) = delete;

    bool ping();

    // 创建参数化 SQL 语句。
    // 返回的 Statement 必须在当前 DbConnection 释放前销毁。
    std::unique_ptr<sql::PreparedStatement> prepare(const std::string &sql);

    // 将连接切换到手动提交模式
    void beginTransaction();

    // 提交事务，并恢复自动提交
    void commitTransaction();

    // 撤销事务，并恢复自动提交
    void rollbackTransaction();

    // Lease 归还前检查和清理连接状态
    bool resetForReuse() noexcept;

  private:
    std::unique_ptr<sql::Connection> conn_;
};

} // namespace http::db