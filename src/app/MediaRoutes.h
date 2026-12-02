#pragma once

namespace http
{
class HttpServer;
}
namespace http::db
{
class DbConnectionPool;
}
namespace http::media
{
class ImageClassifier;
class SpeechClient;
} // namespace http::media
namespace http::redis
{
class Client;
}

namespace http::app
{
bool registerMediaRoutes(
    HttpServer &server,
    db::DbConnectionPool &pool,
    media::ImageClassifier *image,
    media::SpeechClient *speech,
    const redis::Client *redis = nullptr,
    unsigned dailyTtsLimit = 0
);
}
