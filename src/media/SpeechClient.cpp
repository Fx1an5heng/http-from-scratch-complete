#include "SpeechClient.h"
#include "ai/ModelClient.h"
#include "app/Api.h"

#include <algorithm>
#include <string_view>

namespace http::media
{
namespace
{
app::ApiError failure()
{
    return {HttpResponse::k502BadGateway, "Speech provider returned an invalid result"};
}

std::string encode(std::string_view raw)
{
    std::string output;
    constexpr char hex[] = "0123456789ABCDEF";
    for (unsigned char c : raw)
    {
        if ((c >= 'a' && c <= 'z') || (c >= 'A' && c <= 'Z') || (c >= '0' && c <= '9') ||
            c == '-' || c == '_' || c == '.' || c == '~')
        {
            output.push_back(c);
        }
        else
        {
            output.push_back('%');
            output.push_back(hex[c >> 4]);
            output.push_back(hex[c & 15]);
        }
    }
    return output;
}

std::string append(const std::string &url, const std::string &query)
{
    return url + (url.find('?') == std::string::npos ? '?' : '&') + query;
}

bool isBceBosHttpUrl(std::string_view url)
{
    if (url.rfind("http://", 0) != 0)
    {
        return false;
    }
    const auto slash = url.find('/', 7);
    if (slash == std::string_view::npos)
    {
        return false;
    }
    const auto host = url.substr(7, slash - 7);
    if (host == "bj.bcebos.com")
    {
        return true;
    }
    constexpr std::string_view suffix = ".bcebos.com";
    if (host.size() <= suffix.size() || host.substr(host.size() - suffix.size()) != suffix)
    {
        return false;
    }
    const auto prefix = host.substr(0, host.size() - suffix.size());
    return !prefix.empty() && prefix.front() != '.' && prefix.back() != '.' &&
        std::all_of(
            prefix.begin(),
            prefix.end(),
            [](unsigned char c)
            { return (c >= 'a' && c <= 'z') || (c >= '0' && c <= '9') || c == '-' || c == '.'; }
        );
}
} // namespace

SpeechClient::SpeechClient(SpeechConfig config) : config_(std::move(config))
{
    ai::validateHttpOptions({config_.createUrl, "", config_.timeoutMs});
    ai::validateHttpOptions({config_.queryUrl, ""});
    if (config_.fixedToken.empty())
    {
        ai::validateHttpOptions({config_.authUrl, ""});
        if (config_.clientId.empty() || config_.clientSecret.empty())
        {
            throw std::invalid_argument("TTS credentials are required");
        }
    }
}

std::string SpeechClient::accessToken(std::string_view requestId)
{
    if (!config_.fixedToken.empty())
    {
        return config_.fixedToken;
    }
    std::lock_guard<std::mutex> lock(mutex_);
    const auto now = std::chrono::steady_clock::now();
    if (now < expiration_)
    {
        return token_;
    }
    const auto result = ai::getJson(
        {append(
             config_.authUrl,
             "grant_type=client_credentials&client_id=" + encode(config_.clientId) +
                 "&client_secret=" + encode(config_.clientSecret)
         ),
         "",
         4000},
        {requestId, {}}
    );
    try
    {
        token_ = result.at("access_token").get<std::string>();
        const auto lifetime = result.at("expires_in").get<long>();
        if (token_.empty() || token_.size() > 4096 || lifetime <= 0)
        {
            throw failure();
        }
        expiration_ = now + std::chrono::seconds(std::clamp(lifetime - 30, 1L, 86400L));
        return token_;
    }
    catch (const app::Json::exception &)
    {
        throw failure();
    }
}

std::string SpeechClient::create(const std::string &text, std::string_view requestId)
{
    const auto data = ai::postJson(
        {append(config_.createUrl, "access_token=" + encode(accessToken(requestId))),
         "",
         config_.timeoutMs},
        {{"text", app::Json::array({text})},
         {"format", "mp3-16k"},
         {"lang", "zh"},
         {"voice", config_.voice}},
        {requestId, {}}
    );
    try
    {
        auto id = data.at("task_id").get<std::string>();
        if (id.empty() || id.size() > 128 || id.find('\0') != std::string::npos)
        {
            throw failure();
        }
        return id;
    }
    catch (const app::Json::exception &)
    {
        throw failure();
    }
}

nlohmann::json SpeechClient::query(const std::string &id, std::string_view requestId)
{
    const auto data = ai::postJson(
        {append(config_.queryUrl, "access_token=" + encode(accessToken(requestId))),
         "",
         config_.timeoutMs},
        {{"task_ids", app::Json::array({id})}},
        {requestId, {}}
    );
    try
    {
        const auto &task = data.at("tasks_info").at(0);
        const auto status = task.at("task_status").get<std::string>();
        if (status == "Running" || status == "Pending")
        {
            return {{"status", "pending"}};
        }
        if (status == "Failure" || status == "Failed")
        {
            return {{"status", "failed"}};
        }
        if (status != "Success")
        {
            throw failure();
        }
        auto url = task.at("task_result").at("speech_url").get<std::string>();
        if (isBceBosHttpUrl(url))
        {
            url.insert(4, "s");
        }
        if (url.compare(0, 8, "https://") != 0 || url.size() > 4096)
        {
            throw failure();
        }
        try
        {
            ai::validateHttpOptions({url, ""});
        }
        catch (const std::invalid_argument &)
        {
            throw failure();
        }
        return {{"status", "done"}, {"speech_url", url}};
    }
    catch (const app::Json::exception &)
    {
        throw failure();
    }
}
} // namespace http::media
