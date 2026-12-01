#pragma once

#include "ai/ModelClient.h"
#include "db/DbConnectionPool.h"
#include "http/SslConfig.h"
#include "media/SpeechClient.h"
#include "queue/ChatOutbox.h"
#include "redis/Redis.h"

#include <chrono>
#include <optional>
#include <string>
#include <vector>

namespace http::app
{
struct Settings
{
    std::string bind;
    unsigned short port;
    unsigned ioThreads;
    unsigned workers;
    unsigned inflight;
    unsigned maxConnections;
    std::chrono::seconds sessionTtl;
    std::string origin;
    std::vector<std::string> corsOrigins;
    std::string webRoot;
    db::DbPoolConfig database;
    ai::ModelCatalog models;
    std::string imageModel;
    std::string imageLabels;
    std::optional<media::SpeechConfig> speech;
    std::optional<redis::Config> redis;
    std::optional<queue::Config> broker;
    unsigned authRate;
    unsigned apiRate;
    unsigned rateWindow;
    unsigned dailyChatLimit;
    unsigned dailyTtsLimit;
    std::string registerInviteCode;
    bool trustProxy;
    bool secureCookie;
    std::optional<SslConfig> tls;
    bool logRequests;
    bool demos;

    static Settings fromEnvironment();
};
} // namespace http::app
