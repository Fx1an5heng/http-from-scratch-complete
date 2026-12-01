#pragma once

#include <nlohmann/json.hpp>

#include <chrono>
#include <mutex>
#include <string>
#include <string_view>

namespace http::media
{
struct SpeechConfig
{
    std::string createUrl;
    std::string queryUrl;
    std::string authUrl;
    std::string clientId;
    std::string clientSecret;
    std::string fixedToken;
    int voice = 0;
    long timeoutMs = 6000;
};

class SpeechClient
{
  public:
    explicit SpeechClient(SpeechConfig config);
    std::string create(const std::string &text, std::string_view requestId);
    nlohmann::json query(const std::string &id, std::string_view requestId);

  private:
    std::string accessToken(std::string_view requestId);

    SpeechConfig config_;
    std::mutex mutex_;
    std::string token_;
    std::chrono::steady_clock::time_point expiration_{};
};
} // namespace http::media
