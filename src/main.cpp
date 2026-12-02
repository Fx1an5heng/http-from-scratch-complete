#include "app/Application.h"
#include "app/Settings.h"

#include <exception>
#include <iostream>
#include <optional>
#include <stdexcept>
#include <string>
#include <unistd.h>

namespace
{
struct CliOverrides
{
    std::optional<unsigned short> port;
    std::optional<unsigned> ioThreads;
    std::optional<unsigned> workers;
    bool showHelp = false;
};

unsigned parseBound(const char *flag, const char *raw, unsigned minVal, unsigned maxVal)
{
    std::size_t pos = 0;
    const std::string text(raw ? raw : "");
    const unsigned long value = std::stoul(text, &pos);
    if (pos != text.size() || value < minVal || value > maxVal)
    {
        throw std::invalid_argument(std::string("Out of range for ") + flag);
    }
    return static_cast<unsigned>(value);
}

CliOverrides parseCommandLine(int argc, char *argv[])
{
    CliOverrides overrides;
    int opt = 0;
    while ((opt = ::getopt(argc, argv, "p:t:w:h")) != -1)
    {
        switch (opt)
        {
            case 'p':
                overrides.port = static_cast<unsigned short>(parseBound("-p", optarg, 1, 65535));
                break;
            case 't':
                overrides.ioThreads = parseBound("-t", optarg, 1, 32);
                break;
            case 'w':
                overrides.workers = parseBound("-w", optarg, 1, 32);
                break;
            case 'h':
                overrides.showHelp = true;
                return overrides;
            default:
                throw std::invalid_argument("Unsupported command line option");
        }
    }
    return overrides;
}
} // namespace

int main(int argc, char *argv[])
{
    try
    {
        const auto cli = parseCommandLine(argc, argv);
        if (cli.showHelp)
        {
            std::cout << "Usage: " << argv[0] << " [-p port] [-t io_threads] [-w workers]\n";
            return 0;
        }
        auto config = http::app::Settings::fromEnvironment();
        if (cli.port)
        {
            config.port = *cli.port;
        }
        http::app::StudyServer server(std::move(config), "StudyHttpServer");
        if (cli.ioThreads)
        {
            server.setIoThreadCount(*cli.ioThreads);
        }
        if (cli.workers)
        {
            server.setWorkerThreadCount(*cli.workers);
        }
        server.initialize();
        server.start();
        return 0;
    }
    catch (const std::exception &error)
    {
        std::cerr << "Startup failed: " << error.what() << '\n';
        return 1;
    }
}
