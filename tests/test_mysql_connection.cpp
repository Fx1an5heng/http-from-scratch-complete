#include "db/DbConnection.h"
#include <cppconn/connection.h>
#include <cppconn/exception.h>
#include <cppconn/resultset.h>
#include <cppconn/statement.h>
#include <mysql_driver.h>

#include <cstdlib>
#include <exception>
#include <iostream>
#include <memory>

int main()
{
    const char *host = std::getenv("MYSQL_TEST_HOST");
    if (!host) { host = "tcp://127.0.0.1:3306"; }
    const char *user = std::getenv("MYSQL_TEST_USER");
    const char *password = std::getenv("MYSQL_TEST_PASSWORD");

    if (user == nullptr || password == nullptr)
    {
        std::cerr << "Missing MySQL credentials\n";
        return 77;
    }

    try
    {
        http::db::DbConnection connection(host, user, password);

        if (!connection.ping())
        {
            std::cerr << "Database health check failed\n";
            return 1;
        }

        std::cout << "DbConnection test passed!\n";
    }
    catch (const sql::SQLException &e)
    {
        std::cerr << "MySQL error: " << e.what() << ", code=" << e.getErrorCode()
                  << ", SQLState=" << e.getSQLState() << '\n';
        return 1;
    }
    catch (const std::exception &e)
    {
        std::cerr << "Error: " << e.what() << '\n';
        return 1;
    }

    bool rejected = false;

    try
    {
        http::db::DbConnection invalid(
            host, user, "intentionally_wrong_password");
    }
    catch (const sql::SQLException &e)
    {
        rejected = (e.getErrorCode() == 1045);
    }

    if (!rejected)
    {
        std::cerr << "Invalid credential test failed\n";
        return 1;
    }

    std::cout << "Invalid credential test passed!\n";

    return 0;
}
