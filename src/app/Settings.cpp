#include "Settings.h"
#include "Api.h"

#include <arpa/inet.h>
#include <array>
#include <cstdlib>
#include <fstream>
#include <sstream>

namespace http::app
{
namespace
{
std::string setting(const char *name, std::string fallback = {})
{
    const auto *direct = std::getenv(name);
    const auto fromFile = std::string(name) + "_FILE";
    const auto *path = std::getenv(fromFile.c_str());
    if (!path || !*path)
    {
        return direct ? std::string(direct) : std::move(fallback);
    }
    if (direct && *direct)
    {
        throw std::invalid_argument(std::string("Conflicting values for ") + name);
    }
    std::ifstream file(path, std::ios::binary);
    std::array<char, 8193> data{};
    if (!file)
    {
        throw std::invalid_argument("Cannot read " + fromFile);
    }
    file.read(data.data(), data.size());
    if (file.bad() || file.gcount() == static_cast<std::streamsize>(data.size()))
    {
        throw std::invalid_argument("Invalid value file for " + fromFile);
    }
    std::string value(data.data(), static_cast<std::size_t>(file.gcount()));
    if (!value.empty() && value.back() == '\n')
    {
        value.pop_back();
    }
    if (!value.empty() && value.back() == '\r')
    {
        value.pop_back();
    }
    if (value.find('\0') != std::string::npos)
    {
        throw std::invalid_argument("Invalid value file for " + fromFile);
    }
    return value;
}

unsigned range(const char *name, const char *fallback, unsigned maximum, unsigned minimum = 1)
{
    try
    {
        const auto value = unsignedValue(setting(name, fallback), maximum);
        if (value >= minimum)
        {
            return static_cast<unsigned>(value);
        }
    }
    catch (const ApiError &)
    {
    }
    throw std::invalid_argument(std::string("Out of range: ") + name);
}

void validateOrigin(const std::string &origin)
{
    const auto authority = origin.find("://");
    if (authority == std::string::npos || authority + 3 == origin.size() ||
        origin.find_first_of("/?#", authority + 3) != std::string::npos ||
        origin.find_first_of(" \t\r\n") != std::string::npos)
    {
        throw std::invalid_argument("Web origin must contain only a scheme and authority");
    }
    ai::validateHttpOptions({origin, ""});
}

ai::ModelCatalog modelSettings()
{
    const auto factory = ai::makeModelFactory();
    ai::ModelCatalog models;
    const auto timeout = static_cast<long>(range("AI_TIMEOUT_MS", "30000", 60000, 100));
    const auto prompt = setting(
        "AI_SYSTEM_PROMPT",
        "你是一个中文学习助手。回答清楚、给出可验证的例子，并标明你不确定的内容。"
    );
    const auto add =
        [&](const std::string &id, const std::string &prefix, ai::ToolRegistry tools = {})
    {
        auto url = setting((prefix + "_URL").c_str());
        if (url.empty())
        {
            return;
        }
        models.add(
            id,
            factory.create(
                id,
                {{std::move(url), setting((prefix + "_API_KEY").c_str()), timeout},
                 setting((prefix + "_MODEL").c_str()),
                 prompt,
                 std::move(tools)}
            )
        );
    };
    add("bailian", "AI");
    if (auto key = setting("AI_DEEPSEEK_API_KEY"); !key.empty())
    {
        const auto deepseekTimeout =
            static_cast<long>(range("AI_DEEPSEEK_TIMEOUT_MS", "30000", 60000, 100));
        models.add(
            "deepseek",
            factory.create(
                "deepseek",
                {{setting("AI_DEEPSEEK_URL", "https://api.deepseek.com/chat/completions"),
                  std::move(key),
                  deepseekTimeout},
                 setting("AI_DEEPSEEK_MODEL", "deepseek-flash"),
                 prompt,
                 {}}
            )
        );
    }
    add("rag", "AI_RAG");
    if (!setting("AI_TOOLS_URL").empty())
    {
        const auto toolTimeout = static_cast<long>(range("AI_TOOL_TIMEOUT_MS", "6000", 15000, 100));
        add("tools",
            "AI_TOOLS",
            ai::makeStudyTools(
                setting("AI_TIME_TOOL", "1") == "1",
                {setting("AI_WEATHER_URL", "https://api.open-meteo.com/v1/forecast"),
                 "",
                 toolTimeout},
                {setting("AI_GEOCODING_URL", "https://geocoding-api.open-meteo.com/v1/search"),
                 "",
                 toolTimeout}
            ));
    }
    return models;
}
} // namespace

Settings Settings::fromEnvironment()
{
    Settings config{};
    config.bind = setting("HTTP_BIND", "127.0.0.1");
    in_addr parsedBind{};
    if (inet_pton(AF_INET, config.bind.c_str(), &parsedBind) != 1)
    {
        throw std::invalid_argument("HTTP_BIND must be an IPv4 address");
    }
    config.port = static_cast<unsigned short>(range("HTTP_PORT", "8080", 65535));
    config.ioThreads = range("HTTP_IO_THREADS", "2", 32);
    config.workers = range("HTTP_WORKERS", "4", 32);
    config.inflight = range("HTTP_MAX_INFLIGHT", "64", 256);
    config.maxConnections = range("HTTP_MAX_CONNECTIONS", "512", 4096);
    config.sessionTtl = std::chrono::seconds(range("HTTP_SESSION_TTL_SECONDS", "3600", 86400));
    config.origin = setting("HTTP_ORIGIN", "http://127.0.0.1:" + std::to_string(config.port));
    validateOrigin(config.origin);
    config.corsOrigins.push_back(config.origin);
    std::istringstream origins(setting("HTTP_CORS_ORIGINS"));
    for (std::string origin; std::getline(origins, origin, ',');)
    {
        const auto first = origin.find_first_not_of(" \t");
        if (first == std::string::npos)
        {
            throw std::invalid_argument("Empty HTTP_CORS_ORIGINS entry");
        }
        origin = origin.substr(first, origin.find_last_not_of(" \t") - first + 1);
        validateOrigin(origin);
        config.corsOrigins.push_back(std::move(origin));
    }
    config.secureCookie = config.origin.compare(0, 8, "https://") == 0;
    config.webRoot = setting("HTTP_WEB_ROOT", STUDY_WEB_ROOT);
    config.trustProxy = setting("HTTP_TRUST_PROXY") == "1";
    if (config.trustProxy && !config.secureCookie)
    {
        throw std::invalid_argument("HTTP_TRUST_PROXY requires HTTPS in HTTP_ORIGIN");
    }
    auto cert = setting("HTTP_TLS_CERT");
    auto key = setting("HTTP_TLS_KEY");
    if (!cert.empty() || !key.empty())
    {
        if (cert.empty() || key.empty() || !config.secureCookie || config.trustProxy)
        {
            throw std::invalid_argument(
                "Native TLS requires HTTP_TLS_CERT, HTTP_TLS_KEY and an "
                "HTTPS origin without proxy trust"
            );
        }
        config.tls = SslConfig{std::move(cert), std::move(key)};
    }
    config.logRequests = setting("HTTP_LOG_REQUESTS") == "1";
    config.demos = setting("HTTP_ENABLE_DEMOS") == "1";
    config.registerInviteCode = setting("REGISTER_INVITE_CODE");
    if (config.registerInviteCode.size() > 128)
    {
        throw std::invalid_argument("REGISTER_INVITE_CODE must be at most 128 bytes");
    }
    config.database = {
        setting("MYSQL_HOST", "tcp://127.0.0.1:3306"),
        setting("MYSQL_USER"),
        setting("MYSQL_PASSWORD"),
        range("MYSQL_POOL_SIZE", "4", 64)
    };
    if (config.database.user.empty())
    {
        config.database.user = setting("MYSQL_TEST_USER");
    }
    if (config.database.password.empty())
    {
        config.database.password = setting("MYSQL_TEST_PASSWORD");
    }
    if (config.database.user.empty() || config.database.password.empty())
    {
        throw std::invalid_argument("MYSQL_USER and MYSQL_PASSWORD are required");
    }
    config.models = modelSettings();
    config.imageModel = setting("IMAGE_MODEL_PATH");
    config.imageLabels = setting("IMAGE_LABELS_PATH");
    if (config.imageModel.empty() != config.imageLabels.empty())
    {
        throw std::invalid_argument("IMAGE_MODEL_PATH and IMAGE_LABELS_PATH must be set together");
    }
    const auto id = setting("TTS_CLIENT_ID");
    const auto access = setting("TTS_ACCESS_TOKEN");
    if (!id.empty() || !access.empty())
    {
        config.speech = media::SpeechConfig{
            setting("TTS_CREATE_URL", "https://aip.baidubce.com/rpc/2.0/tts/v1/create"),
            setting("TTS_QUERY_URL", "https://aip.baidubce.com/rpc/2.0/tts/v1/query"),
            setting("TTS_AUTH_URL", "https://aip.baidubce.com/oauth/2.0/token"),
            id,
            setting("TTS_CLIENT_SECRET"),
            access,
            static_cast<int>(range("TTS_VOICE", "0", 99999, 0)),
            static_cast<long>(range("TTS_TIMEOUT_MS", "6000", 60000, 100))
        };
    }
    if (auto host = setting("REDIS_HOST"); !host.empty())
    {
        config.redis = redis::Config{
            host,
            static_cast<unsigned short>(range("REDIS_PORT", "6379", 65535)),
            setting("REDIS_USERNAME"),
            setting("REDIS_PASSWORD"),
            setting("REDIS_PREFIX", "http-study:v1"),
            range("REDIS_POOL_SIZE", "8", 64)
        };
        config.authRate = range("REDIS_AUTH_LIMIT", "10", 10000);
        config.apiRate = range("REDIS_API_LIMIT", "120", 10000);
        config.rateWindow = range("REDIS_RATE_WINDOW_SECONDS", "60", 3600);
        config.dailyChatLimit = range("REDIS_DAILY_CHAT_LIMIT", "0", 10000, 0);
        config.dailyTtsLimit = range("REDIS_DAILY_TTS_LIMIT", "0", 10000, 0);
    }
    if (auto host = setting("MQ_HOST"); !host.empty())
    {
        config.broker = queue::Config{
            host,
            static_cast<unsigned short>(range("MQ_PORT", "5672", 65535)),
            setting("MQ_USER"),
            setting("MQ_PASSWORD"),
            setting("MQ_VHOST", "/"),
            setting("MQ_QUEUE", "http-study.chat.v1")
        };
    }
    return config;
}
} // namespace http::app
