#include "http/HttpServer.h"
#include "http/HttpTcpListener.h"
#include "app/ShutdownSignals.h"

#include <muduo/base/CurrentThread.h>
#include <muduo/base/Logging.h>
#include <muduo/net/EventLoop.h>
#include <muduo/net/InetAddress.h>

#include <chrono>
#include <filesystem>
#include <fstream>
#include <iostream>
#include <stdexcept>
#include <string>
#include <thread>

namespace
{
// 拓扑测试模式：直接验证 HttpTcpListener 的多 I/O 线程绑定与连接所属线程一致性
int testListener(unsigned short port)
{
    muduo::net::EventLoop loop;
    http::HttpTcpListener listener(&loop, muduo::net::InetAddress(port, true), "ListenerTest");
    listener.start(
        2,
        8,
        [](const auto &conn) { conn->getLoop()->assertInLoopThread(); },
        [&loop](const auto &conn, auto *buffer, auto)
        {
            conn->getLoop()->assertInLoopThread();
            const auto newline = buffer->findEOL();
            if (!newline)
            {
                return;
            }
            const std::string payload(buffer->peek(), newline + 1);
            buffer->retrieveUntil(newline + 1);
            if (payload == "stop\n")
            {
                loop.quit();
            }
            else
            {
                conn->send(std::to_string(muduo::CurrentThread::tid()) + "\n");
            }
        },
        {}
    );
    std::cout << "ready" << std::endl;
    loop.loop();
    return 0;
}
} // namespace

int main(int argc, char **argv)
{
    if (argc != 3 && argc != 4)
    {
        return 2;
    }
    const auto port = static_cast<unsigned short>(std::stoi(argv[1]));
    const std::filesystem::path gates(argv[2]);
    muduo::Logger::setLogLevel(muduo::Logger::WARN);
    const std::string mode = argc == 4 ? argv[3] : "";
    if (mode == "topology")
    {
        return testListener(port);
    }
    muduo::net::EventLoop loop;
    http::HttpServer server(&loop, muduo::net::InetAddress(port, true), "HttpTest");
    http::app::ShutdownSignals signals(loop, server);
    server.setIoThreadCount(2);
    server.setWorkerThreadCount(mode == "slow-writes" ? 2 : 1);
    server.setMaxInFlightTasks(2);
    // 按测试场景启用不同模式：连接上限、慢响应写排空、SSE 背压熔断
    if (mode == "limit")
    {
        server.setMaxConnections(2);
    }
    if (mode == "slow-writes")
    {
        server.Get(
            "/bulk",
            [](const http::HttpRequest &, http::HttpResponse *response)
            { response->setBody(std::string(8 * 1024 * 1024, 'x')); }
        );
    }
    if (mode == "sse-backpressure")
    {
        server.Get(
            "/flood",
            [&gates](const http::HttpRequest &, http::HttpResponse *response)
            {
                if (!response->startEventStream())
                {
                    throw std::runtime_error("Expected an event stream");
                }
                const std::string data(4096, 'x');
                for (int index = 0; index < 8192; ++index)
                {
                    if (!response->sendEvent("delta", data))
                    {
                        std::ofstream(gates / "sse-stopped") << index << '\n';
                        return;
                    }
                }
                std::ofstream(gates / "sse-unbounded");
            }
        );
    }
    // 通过临时目录下的门控文件与 Python 测试进程同步阻塞/放行时机
    server.addDynamicRoute(
        http::HttpRequest::kGet,
        "/work/:id",
        [&gates](const http::HttpRequest &request, http::HttpResponse *response)
        {
            const auto id = request.getPathParameters("id");
            if (id == "throw")
            {
                throw std::runtime_error("test handler threw");
            }
            std::ofstream(gates / ("entered-" + id)) << id << '\n';
            if (id == "hold")
            {
                using namespace std::chrono;
                const auto deadline = steady_clock::now() + seconds(8);
                while (!std::filesystem::exists(gates / "release"))
                {
                    if (steady_clock::now() >= deadline)
                    {
                        throw std::runtime_error("test gate timed out");
                    }
                    std::this_thread::sleep_for(milliseconds(5));
                }
            }
            response->setBody(id);
        }
    );
    server.Post(
        "/echo",
        [](const http::HttpRequest &request, http::HttpResponse *response)
        { response->setBody(request.getBody()); }
    );
    server.setHttpCallback([](const http::HttpRequest &, http::HttpResponse *response)
                           { response->setBody("fallback"); });
    server.start();
    std::cout << "ready" << std::endl;
    loop.loop();
}
